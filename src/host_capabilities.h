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

struct LinuxMemoryInfo
{
    quint64 totalMiB = 0;
    quint64 availableMiB = 0;
};

LinuxMemoryInfo parseLinuxMemoryInfo(const QString &contents);
LinuxMemoryInfo readLinuxMemoryInfo();
bool canAllocateGuestMemory(const LinuxMemoryInfo &memory, quint64 guestMiB,
                            quint64 hostReserveMiB, QString *reason = nullptr);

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
    bool kvmDeviceAvailable = false;
    quint64 memoryTotalMiB = 0;
    quint64 memoryAvailableMiB = 0;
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
