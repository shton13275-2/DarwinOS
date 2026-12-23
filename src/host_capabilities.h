#pragma once
#include <QString>

struct HostCapabilities
{
    QString operatingSystem;
    QString architecture;
    bool isWindows = false;
    bool firmwareVirtualizationEnabled = false;
    bool hypervisorPresent = false;

    static HostCapabilities detect();
    QString summary() const;
};
