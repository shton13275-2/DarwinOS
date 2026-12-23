#include "host_capabilities.h"

#include <QSysInfo>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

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
    return result;
}

QString HostCapabilities::summary() const
{
    QString result = QStringLiteral("Host: %1 (%2)")
                         .arg(operatingSystem, architecture);
    if (!isWindows) {
        result += QStringLiteral("\nWindows-specific virtualization checks are unavailable.");
        return result;
    }
    result += QStringLiteral("\nCPU virtualization available to Windows: %1")
                  .arg(virtualizationAvailableToWindows
                           ? QStringLiteral("yes")
                           : QStringLiteral("not detected"));
    result += QStringLiteral(
        "\nThis check does not determine whether a hypervisor feature is installed.");
    return result;
}
