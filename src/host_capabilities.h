#pragma once
#include <QString>

struct HostCapabilities
{
    QString operatingSystem;
    QString architecture;
    bool isWindows = false;
    bool virtualizationAvailableToWindows = false;

    static HostCapabilities detect();
    QString summary() const;
};
