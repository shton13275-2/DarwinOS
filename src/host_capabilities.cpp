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
QString runQemuProbe(const QString &program, const QStringList &arguments)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start();
    if (!process.waitForStarted(1500))
        return {};
    if (!process.waitForFinished(2000)) {
        process.kill();
        process.waitForFinished(500);
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return {};
    return QString::fromLocal8Bit(process.readAll()).trimmed();
}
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
#endif

    QString executableName = QStringLiteral("qemu-system-x86_64");
#ifdef Q_OS_WIN
    executableName += QStringLiteral(".exe");
#endif
    result.qemuExecutable = QStandardPaths::findExecutable(executableName);
    if (!result.qemuExecutable.isEmpty()) {
        const QString version = runQemuProbe(
            result.qemuExecutable, {QStringLiteral("--version")});
        if (!version.isEmpty()) {
            result.qemuAvailable = true;
            result.qemuVersion = version.section(QLatin1Char('\n'), 0, 0);
        }

        // This reports whether this QEMU binary was built with WHPX support.
        // It does not prove that the Windows optional feature is enabled.
        const QString accelerators = runQemuProbe(
            result.qemuExecutable, {QStringLiteral("-accel"),
                                    QStringLiteral("help")});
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
    result += QStringLiteral(
        "\nWHPX Windows optional-feature state is not checked by this diagnostic.");
    return result;
}
