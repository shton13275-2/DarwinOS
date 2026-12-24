#include "host_capabilities.h"
#include "qemu_executable_finder.h"

#include <QFile>
#include <QProcess>
#include <QStringList>
#include <QSysInfo>
#include <cstring>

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
    // Keep stdout/stderr even on a non-zero exit code. DISM can emit a
    // useful localized/English feature state alongside diagnostics; the
    // caller's parser will accept only an explicit Enabled/Disabled state.
    return QString::fromLocal8Bit(process.readAll()).trimmed();
}

#ifdef Q_OS_WIN
bool detectWindowsHypervisorPresent()
{
    // Use the documented WMI/CIM property rather than an undocumented or
    // architecture-dependent processor-feature index.
    const QString output = runProcessProbe(
        QStringLiteral("powershell.exe"),
        {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
         QStringLiteral("-Command"),
         QStringLiteral("(Get-CimInstance -ClassName Win32_ComputerSystem).HypervisorPresent")},
        3000, 8000);
    return output.compare(QStringLiteral("True"), Qt::CaseInsensitive) == 0;
}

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
    // Prefer the Windows DISM binary by absolute path. QProcess does not
    // inherit the same command-resolution behavior as an interactive shell
    // in every packaged launch environment.
    const QString windowsDirectory =
        qEnvironmentVariable("WINDIR", QStringLiteral("C:/Windows"));
    const QString dismPath =
        QDir(windowsDirectory).filePath(QStringLiteral("System32/dism.exe"));
    QString output = runProcessProbe(
        dismPath,
        {QStringLiteral("/Online"), QStringLiteral("/Get-FeatureInfo"),
         QStringLiteral("/FeatureName:HypervisorPlatform"),
         QStringLiteral("/English")},
        5000, 30000);
    WHPXFeatureState state = parseWHPXFeatureState(output);
    if (state != WHPXFeatureState::Unknown)
        return state;

    // Fallback to the same Windows PowerShell feature API exposed to admins.
    // Emit only the state token, avoiding localized DISM formatting.
    output = runProcessProbe(
        QStringLiteral("powershell.exe"),
        {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
         QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
         QStringLiteral("-Command"),
         QStringLiteral("(Get-WindowsOptionalFeature -Online -FeatureName HypervisorPlatform).State.ToString()")},
        10000, 45000);
    const QString normalized = output.trimmed();
    if (normalized.compare(QStringLiteral("Enabled"), Qt::CaseInsensitive) == 0)
        return WHPXFeatureState::Enabled;
    if (normalized.compare(QStringLiteral("Disabled"), Qt::CaseInsensitive) == 0)
        return WHPXFeatureState::Disabled;
    return WHPXFeatureState::Unknown;
#else
    return WHPXFeatureState::Unknown;
#endif
}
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
    // Opening /dev/kvm read-write checks device presence and current-user access.
    // The descriptor is closed immediately; this probe does not create a VM.
    QFile kvmDevice(QStringLiteral("/dev/kvm"));
    result.kvmDeviceAvailable = kvmDevice.open(QIODevice::ReadWrite);
    if (result.kvmDeviceAvailable)
        kvmDevice.close();
#endif

#ifdef Q_OS_WIN
    result.isWindows = true;
    // PF_VIRT_FIRMWARE_ENABLED: virtualization is enabled in firmware and
    // exposed to Windows. It can be false when another hypervisor owns the
    // virtualization extensions, so it is not a definitive BIOS-setting test.
    constexpr DWORD virtualFirmwareEnabledFeature = 21;
    result.virtualizationAvailableToWindows =
        IsProcessorFeaturePresent(virtualFirmwareEnabledFeature) != FALSE;
    // Query the actual Windows hypervisor state through WMI. Do not use
    // IsProcessorFeaturePresent(34): that index is not PF_HYPERVISOR_PRESENT
    // on x86/x64 Windows SDKs.
    result.windowsHypervisorPresent = detectWindowsHypervisorPresent();
    result.whpxFeatureState = detectWHPXFeatureState();
#endif

    result.qemuExecutable = findQemuExecutable();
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
    // A non-elevated process may be unable to query optional-feature state
    // even though WHPX is enabled. Treat Unknown as "probe at QEMU startup";
    // an explicit Disabled result still blocks WHPX selection.
    return isWindows && qemuAvailable && qemuWHPXSupported &&
           (virtualizationAvailableToWindows || windowsHypervisorPresent) &&
           whpxFeatureState != WHPXFeatureState::Disabled;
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
        const bool virtualizationActive =
            virtualizationAvailableToWindows || windowsHypervisorPresent;
        result += QStringLiteral("\nCPU virtualization available to Windows: %1")
                      .arg(virtualizationActive
                               ? QStringLiteral("yes (firmware enabled or hypervisor active)")
                               : QStringLiteral("not detected"));
        result += QStringLiteral("\nWindows hypervisor present: %1")
                      .arg(windowsHypervisorPresent ? QStringLiteral("yes")
                                                    : QStringLiteral("no"));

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
                      .arg(kvmDeviceAvailable ? QStringLiteral("accessible")
                                               : QStringLiteral("missing or inaccessible"));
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
