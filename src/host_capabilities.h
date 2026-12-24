#pragma once

#include <QString>
#include <QStringList>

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
    QString cpuModel;
    bool cpuFeatureProbeAvailable = false;
    bool cpuSse42 = false;
    bool cpuAvx = false;
    bool cpuAvx2 = false;
    bool isWindows = false;
    bool isLinux = false;
    bool virtualizationAvailableToWindows = false;
    bool windowsHypervisorPresent = false;
    bool kvmDeviceAvailable = false;
    WHPXFeatureState whpxFeatureState = WHPXFeatureState::Unknown;
    QString qemuExecutable;
    QString qemuVersion;
    QString qemuCpuHelp;
    bool qemuAvailable = false;
    bool qemuWHPXSupported = false;
    bool qemuKvmSupported = false;

    static HostCapabilities detect();
    bool canUseWHPX() const;
    bool canUseKVM() const;
    QString summary() const;
};
