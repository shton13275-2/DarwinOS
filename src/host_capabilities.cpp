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
    // Windows processor-feature identifiers: PF_VIRT_FIRMWARE_ENABLED and
    // PF_HYPERVISOR_PRESENT. These checks intentionally report separate facts.
    constexpr DWORD virtualFirmwareEnabledFeature = 21;
    constexpr DWORD hypervisorPresentFeature = 34;
    result.firmwareVirtualizationEnabled =
        IsProcessorFeaturePresent(virtualFirmwareEnabledFeature) != FALSE;
    result.hypervisorPresent =
        IsProcessorFeaturePresent(hypervisorPresentFeature) != FALSE;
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
    result += QStringLiteral("\nFirmware virtualization: %1")
                  .arg(firmwareVirtualizationEnabled
                           ? QStringLiteral("enabled")
                           : QStringLiteral("not detected"));
    result += QStringLiteral("\nHypervisor currently active: %1")
                  .arg(hypervisorPresent ? QStringLiteral("yes") : QStringLiteral("no"));
    result += QStringLiteral(
        "\nNote: this does not confirm that Windows Hypervisor Platform is installed.");
    return result;
}
