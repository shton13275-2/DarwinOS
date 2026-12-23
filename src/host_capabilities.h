#pragma once

#include <QString>

enum class WHPXFeatureState
{
    Enabled,
    Disabled,
    Unknown
};

// Parses the English DISM /Get-FeatureInfo output. Kept pure for unit tests.
WHPXFeatureState parseWHPXFeatureState(const QString &output);

struct HostCapabilities
{
    QString operatingSystem;
    QString architecture;
    bool isWindows = false;
    bool virtualizationAvailableToWindows = false;
    WHPXFeatureState whpxFeatureState = WHPXFeatureState::Unknown;
    QString qemuExecutable;
    QString qemuVersion;
    bool qemuAvailable = false;
    bool qemuWHPXSupported = false;

    static HostCapabilities detect();
    QString summary() const;
};
