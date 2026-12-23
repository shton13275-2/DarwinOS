#include "host_capabilities.h"

#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QSysInfo>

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
    }

    return result;
}

QString HostCapabilities::summary() const
{
    QString result = QStringLiteral("Host: %1 (%2)")
                         .arg(operatingSystem, architecture);
    if (isWindows) {
        result += QStringLiteral("\nCPU virtualization available to Windows: %1")
                      .arg(virtualizationAvailableToWindows
                               ? QStringLiteral("yes")
                               : QStringLiteral("not detected"));
    } else {
        result += QStringLiteral("\nWindows-specific virtualization checks are unavailable.");
    }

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

    result += QStringLiteral("\nQEMU: ");
    if (qemuAvailable) {
        result += qemuVersion;
        result += QStringLiteral("\nQEMU executable: %1").arg(qemuExecutable);
        result += QStringLiteral("\nWHPX support in QEMU build: %1")
                      .arg(qemuWHPXSupported ? QStringLiteral("yes")
                                             : QStringLiteral("not detected"));
    } else {
        result += QStringLiteral("qemu-system-x86_64 not found or could not be started.");
    }
    return result;
}
