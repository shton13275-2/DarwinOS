#pragma once

#include <QString>

struct HostCapabilities
{
    QString operatingSystem;
    QString architecture;
    bool isWindows = false;
    bool virtualizationAvailableToWindows = false;
    QString qemuExecutable;
    QString qemuVersion;
    bool qemuAvailable = false;
    bool qemuWHPXSupported = false;

    static HostCapabilities detect();
    QString summary() const;
};
