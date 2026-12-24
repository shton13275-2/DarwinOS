#include "host_capabilities.h"

#include <QFile>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QSysInfo>
#include <cstring>
#ifdef Q_OS_LINUX
#include <linux/kvm.h>
#include <sys/ioctl.h>
#endif

#ifdef Q_OS_WIN
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#endif
#endif

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace
{
QString runProcessProbe(const QString &program, const QStringList &arguments,
                        int startTimeoutMs, int finishTimeoutMs)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start();
    if (!process.waitForStarted(startTimeoutMs))
        return {};
    if (!process.waitForFinished(finishTimeoutMs)) {
        process.kill();
        process.waitForFinished(500);
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return {};
    return QString::fromLocal8Bit(process.readAll()).trimmed();
}

#ifdef Q_OS_WIN
QString detectCpuModel()
{
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    int registers[4] = {};
    __cpuid(registers, static_cast<int>(0x80000000));
    const unsigned int maxExtendedLeaf = static_cast<unsigned int>(registers[0]);
    if (maxExtendedLeaf < 0x80000004)
        return {};

    char brand[49] = {};
    for (unsigned int leaf = 0; leaf < 3; ++leaf) {
        __cpuid(registers, static_cast<int>(0x80000002 + leaf));
        std::memcpy(brand + leaf * 16, registers, 16);
    }
    return QString::fromLocal8Bit(brand).trimmed();
#else
    return {};
#endif
}
#endif

WHPXFeatureState detectWHPXFeatureState()
{
#ifdef Q_OS_WIN
    // Query only; never enable or modify a Windows optional feature.
    // /English makes parsing stable across localized Windows installations.
    const QString output = runProcessProbe(
        QStringLiteral("dism.exe"),
        {QStringLiteral("/Online"), QStringLiteral("/Get-FeatureInfo"),
         QStringLiteral("/FeatureName:HypervisorPlatform"),
         QStringLiteral("/English"), QStringLiteral("/NoRestart")},
        2000, 8000);
    return parseWHPXFeatureState(output);
#else
    return WHPXFeatureState::Unknown;
#endif
}
}

LinuxMemoryInfo parseLinuxMemoryInfo(const QString &contents)
{
    LinuxMemoryInfo result;
    const QStringList lines = contents.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const qsizetype separator = line.indexOf(QLatin1Char(':'));
        if (separator < 0)
            continue;
        const QString key = line.left(separator).trimmed();
        if (key != QStringLiteral("MemTotal") &&
            key != QStringLiteral("MemAvailable"))
            continue;
        const QString value = line.mid(separator + 1).trimmed().section(
            QLatin1Char(' '), 0, 0);
        bool ok = false;
        const quint64 kib = value.toULongLong(&ok);
        if (!ok)
            continue;
        if (key == QStringLiteral("MemTotal"))
            result.totalMiB = kib / 1024;
        else
            result.availableMiB = kib / 1024;
    }
    return result;
}

LinuxMemoryInfo readLinuxMemoryInfo()
{
    QFile meminfo(QStringLiteral("/proc/meminfo"));
    if (!meminfo.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    LinuxMemoryInfo result = parseLinuxMemoryInfo(
        QString::fromLatin1(meminfo.readAll()));

#ifdef Q_OS_LINUX
    QString cgroupDirectory = QStringLiteral("/sys/fs/cgroup");
    QFile selfCgroup(QStringLiteral("/proc/self/cgroup"));
    if (selfCgroup.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QStringList groups = QString::fromLatin1(selfCgroup.readAll())
                                       .split(QLatin1Char('\n'));
        for (const QString &group : groups) {
            if (group.startsWith(QStringLiteral("0::"))) {
                const QString relative = group.mid(3).trimmed();
                if (!relative.isEmpty() && relative != QStringLiteral("/"))
                    cgroupDirectory = QDir(cgroupDirectory).filePath(relative.mid(1));
                break;
            }
        }
    }
    QFile limitFile(QDir(cgroupDirectory).filePath(QStringLiteral("memory.max")));
    QFile currentFile(QDir(cgroupDirectory).filePath(QStringLiteral("memory.current")));
    if (limitFile.open(QIODevice::ReadOnly | QIODevice::Text) &&
        currentFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QByteArray limitText = limitFile.readAll().trimmed();
        bool limitOk = false;
        const quint64 limitBytes = limitText.toULongLong(&limitOk);
        bool currentOk = false;
        const quint64 currentBytes =
            currentFile.readAll().trimmed().toULongLong(&currentOk);
        if (limitOk && currentOk && limitBytes > 0) {
            const quint64 limitMiB = limitBytes / (1024 * 1024);
            const quint64 remainingMiB =
                currentBytes >= limitBytes ? 0 :
                (limitBytes - currentBytes) / (1024 * 1024);
            result.totalMiB = result.totalMiB == 0
                ? limitMiB : qMin(result.totalMiB, limitMiB);
            result.availableMiB = qMin(result.availableMiB, remainingMiB);
        }
    }
#endif
    return result;
}

bool canAllocateGuestMemory(const LinuxMemoryInfo &memory, quint64 guestMiB,
                            quint64 hostReserveMiB, QString *reason)
{
    const auto fail = [reason](const QString &message) {
        if (reason)
            *reason = message;
        return false;
    };
    if (memory.totalMiB == 0)
        return fail(QStringLiteral("Linux available-memory information is unavailable."));
    const quint64 safeGuestMiB = memory.availableMiB > hostReserveMiB
        ? memory.availableMiB - hostReserveMiB : 0;
    if (guestMiB > safeGuestMiB) {
        return fail(QStringLiteral(
            "Not enough safe host memory for this VM: guest requests %1 MiB, "
            "%2 MiB is currently available, and DarwinOS reserves %3 MiB for the host.")
            .arg(guestMiB).arg(memory.availableMiB).arg(hostReserveMiB));
    }
    if (reason)
        reason->clear();
    return true;
}

WHPXFeatureState parseWHPXFeatureState(const QString &output)
{
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        const qsizetype separator = trimmed.indexOf(QLatin1Char(':'));
        if (separator < 0 ||
            trimmed.left(separator).trimmed().compare(
                QStringLiteral("State"), Qt::CaseInsensitive) != 0)
            continue;

        const QString value = trimmed.mid(separator + 1).trimmed();
        if (value.compare(QStringLiteral("Enabled"), Qt::CaseInsensitive) == 0)
            return WHPXFeatureState::Enabled;
        if (value.compare(QStringLiteral("Disabled"), Qt::CaseInsensitive) == 0)
            return WHPXFeatureState::Disabled;
        return WHPXFeatureState::Unknown;
    }
    return WHPXFeatureState::Unknown;
}

HostCapabilities HostCapabilities::detect()
{
    HostCapabilities result;
    result.operatingSystem = QSysInfo::prettyProductName();
    if (result.operatingSystem.isEmpty())
        result.operatingSystem = QSysInfo::kernelType() + QLatin1Char(' ') +
                                 QSysInfo::kernelVersion();
    result.architecture = QSysInfo::currentCpuArchitecture();

#ifdef Q_OS_LINUX
    // Read the Linux kernel's normalized CPU model label for diagnostics.
    QFile cpuInfo(QStringLiteral("/proc/cpuinfo"));
    if (cpuInfo.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!cpuInfo.atEnd()) {
            const QByteArray line = cpuInfo.readLine();
            if (line.startsWith("model name")) {
                result.cpuModel = QString::fromLocal8Bit(line.mid(line.indexOf(':') + 1)).trimmed();
                break;
            }
        }
    }
#endif

#ifdef Q_OS_WIN
    result.cpuModel = detectCpuModel();
#if defined(_M_X64) || defined(_M_IX86)
    // These Windows processor-feature identifiers describe x86 features.
    // Do not report them as unavailable on non-x86 Windows hosts.
    constexpr DWORD sse42Feature = 38;
    constexpr DWORD avxFeature = 39;
    constexpr DWORD avx2Feature = 40;
    result.cpuFeatureProbeAvailable = true;
    result.cpuSse42 = IsProcessorFeaturePresent(sse42Feature) != FALSE;
    result.cpuAvx = IsProcessorFeaturePresent(avxFeature) != FALSE;
    result.cpuAvx2 = IsProcessorFeaturePresent(avx2Feature) != FALSE;
#endif
#endif

#ifdef Q_OS_LINUX
    result.isLinux = true;
    // Open /dev/kvm and query its API version to verify device access and kernel support.
    // The descriptor is closed immediately; this probe does not create a VM.
    QFile kvmDevice(QStringLiteral("/dev/kvm"));
    result.kvmDeviceAvailable = kvmDevice.open(QIODevice::ReadWrite);
    if (result.kvmDeviceAvailable) {
        const int apiVersion = ioctl(kvmDevice.handle(), KVM_GET_API_VERSION, 0);
        result.kvmDeviceAvailable = apiVersion == KVM_API_VERSION;
        kvmDevice.close();
    }
    const LinuxMemoryInfo memory = readLinuxMemoryInfo();
    result.memoryTotalMiB = memory.totalMiB;
    result.memoryAvailableMiB = memory.availableMiB;
#endif

#ifdef Q_OS_WIN
    result.isWindows = true;
    // PF_VIRT_FIRMWARE_ENABLED: virtualization is enabled in firmware and
    // exposed to Windows. It can be false when another hypervisor owns the
    // virtualization extensions, so it is not a definitive BIOS-setting test.
    constexpr DWORD virtualFirmwareEnabledFeature = 21;
    result.virtualizationAvailableToWindows =
        IsProcessorFeaturePresent(virtualFirmwareEnabledFeature) != FALSE;
    result.whpxFeatureState = detectWHPXFeatureState();
#endif

    QString executableName = QStringLiteral("qemu-system-x86_64");
#ifdef Q_OS_WIN
    executableName += QStringLiteral(".exe");
#endif
    result.qemuExecutable = QStandardPaths::findExecutable(executableName);
    if (!result.qemuExecutable.isEmpty()) {
        const QString version = runProcessProbe(
            result.qemuExecutable, {QStringLiteral("--version")}, 1500, 2000);
        if (!version.isEmpty()) {
            result.qemuAvailable = true;
            result.qemuVersion = version.section(QLatin1Char('\n'), 0, 0);
        }

        // This reports whether this QEMU binary was built with WHPX support.
        // It does not prove that the Windows optional feature is enabled.
        const QString accelerators = runProcessProbe(
            result.qemuExecutable, {QStringLiteral("-accel"),
                                    QStringLiteral("help")}, 1500, 2000);
        result.qemuWHPXSupported =
            accelerators.contains(QStringLiteral("whpx"), Qt::CaseInsensitive);
        result.qemuKvmSupported =
            accelerators.contains(QStringLiteral("kvm"), Qt::CaseInsensitive);

        // Query the CPU models supported by this exact QEMU binary. This is
        // diagnostic only: it does not change the VM's selected CPU model.
        result.qemuCpuHelp = runProcessProbe(
            result.qemuExecutable, {QStringLiteral("-cpu"), QStringLiteral("help")},
            1500, 3000);
    }

    return result;
}

bool HostCapabilities::canUseWHPX() const
{
    return isWindows && qemuAvailable && qemuWHPXSupported &&
           virtualizationAvailableToWindows &&
           whpxFeatureState == WHPXFeatureState::Enabled;
}

bool HostCapabilities::canUseKVM() const
{
    return isLinux && qemuAvailable && qemuKvmSupported && kvmDeviceAvailable;
}

QString HostCapabilities::summary() const
{
    QString result = QStringLiteral("Host: %1 (%2)")
                         .arg(operatingSystem, architecture);

    result += QStringLiteral("\nCPU model: %1")
                  .arg(cpuModel.isEmpty() ? QStringLiteral("unavailable") : cpuModel);
    if (isWindows) {
        if (cpuFeatureProbeAvailable) {
            const auto availability = [](bool available) {
                return available ? QStringLiteral("available")
                                 : QStringLiteral("not exposed to Windows");
            };
            result += QStringLiteral("\nWindows-visible CPU features: SSE4.2=%1, AVX=%2, AVX2=%3")
                          .arg(availability(cpuSse42),
                               availability(cpuAvx),
                               availability(cpuAvx2));
        } else {
            result += QStringLiteral("\nWindows-visible CPU features: unknown");
        }
        result += QStringLiteral("\nCPU virtualization available to Windows: %1")
                      .arg(virtualizationAvailableToWindows
                               ? QStringLiteral("yes")
                               : QStringLiteral("not detected"));

        result += QStringLiteral("\nWHPX Windows optional feature: ");
        switch (whpxFeatureState) {
        case WHPXFeatureState::Enabled:
            result += QStringLiteral("enabled");
            break;
        case WHPXFeatureState::Disabled:
            result += QStringLiteral("disabled");
            break;
        case WHPXFeatureState::Unknown:
            result += QStringLiteral("unknown (query unavailable or inconclusive)");
            break;
        }
    } else if (isLinux) {
        result += QStringLiteral("\nLinux CPU feature details: not yet enumerated");
    }

    if (isLinux) {
        result += QStringLiteral("\nKVM device (/dev/kvm): %1")
                      .arg(kvmDeviceAvailable ? QStringLiteral("accessible (KVM API ready)")
                                               : QStringLiteral("missing or inaccessible"));
        result += QStringLiteral("\nHost memory: %1 MiB total, %2 MiB available")
                      .arg(memoryTotalMiB).arg(memoryAvailableMiB);
    }

    result += QStringLiteral("\nQEMU: ");
    if (qemuAvailable) {
        result += qemuVersion;
        result += QStringLiteral("\nQEMU executable: %1").arg(qemuExecutable);
        if (isWindows) {
        result += QStringLiteral("\nWHPX support in QEMU build: %1")
                      .arg(qemuWHPXSupported ? QStringLiteral("yes")
                                             : QStringLiteral("not detected"));
        }
        if (isLinux) {
            result += QStringLiteral("\nKVM support in QEMU build: %1")
                          .arg(qemuKvmSupported ? QStringLiteral("yes")
                                                : QStringLiteral("not detected"));
        }
        if (!qemuCpuHelp.isEmpty()) {
            const QStringList cpuHelpLines =
                qemuCpuHelp.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            result += QStringLiteral("\nQEMU CPU model list (first 12 lines):\n%1")
                          .arg(cpuHelpLines.mid(0, 12).join(QLatin1Char('\n')));
        } else {
            result += QStringLiteral("\nQEMU CPU model list: unavailable");
        }
    } else {
        result += QStringLiteral("qemu-system-x86_64 not found or could not be started.");
    }
    return result;
}
