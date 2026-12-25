#pragma once
#include "vm_config.h"
#include <QSettings>

namespace SetupDraft {
inline bool exists(QSettings &s) {
    return s.value(QStringLiteral("setup/draft/present"), false).toBool();
}
inline bool save(QSettings &s, const VmConfig &c) {
    s.setValue(QStringLiteral("setup/draft/id"), c.id);
    s.setValue(QStringLiteral("setup/draft/name"), c.name);
    s.setValue(QStringLiteral("setup/draft/cpuCores"), c.cpuCores);
    s.setValue(QStringLiteral("setup/draft/memoryMiB"), c.memoryMiB);
    s.setValue(QStringLiteral("setup/draft/diskGiB"), c.diskGiB);
    s.setValue(QStringLiteral("setup/draft/ovmfCodePath"), c.ovmfCodePath);
    s.setValue(QStringLiteral("setup/draft/ovmfVarsPath"), c.ovmfVarsPath);
    s.setValue(QStringLiteral("setup/draft/openCoreDiskPath"), c.openCoreDiskPath);
    s.setValue(QStringLiteral("setup/draft/systemDiskPath"), c.systemDiskPath);
    s.setValue(QStringLiteral("setup/draft/installerIsoPath"), c.installerIsoPath);
    s.setValue(QStringLiteral("setup/draft/present"), true);
    s.sync();
    return s.status() == QSettings::NoError;
}
inline bool restore(QSettings &s, VmConfig &c) {
    if (!exists(s)) return false;
    const QUuid id(s.value(QStringLiteral("setup/draft/id")).toString());
    if (id.isNull()) return false;
    c.id = id.toString(QUuid::WithoutBraces);
    c.name = s.value(QStringLiteral("setup/draft/name"), c.name).toString();
    c.cpuCores = s.value(QStringLiteral("setup/draft/cpuCores"), c.cpuCores).toInt();
    c.memoryMiB = s.value(QStringLiteral("setup/draft/memoryMiB"), c.memoryMiB).toInt();
    c.diskGiB = s.value(QStringLiteral("setup/draft/diskGiB"), c.diskGiB).toInt();
    c.ovmfCodePath = s.value(QStringLiteral("setup/draft/ovmfCodePath"), c.ovmfCodePath).toString();
    c.ovmfVarsPath = s.value(QStringLiteral("setup/draft/ovmfVarsPath"), c.ovmfVarsPath).toString();
    c.openCoreDiskPath = s.value(QStringLiteral("setup/draft/openCoreDiskPath"), c.openCoreDiskPath).toString();
    c.systemDiskPath = s.value(QStringLiteral("setup/draft/systemDiskPath"), c.systemDiskPath).toString();
    c.installerIsoPath = s.value(QStringLiteral("setup/draft/installerIsoPath"), c.installerIsoPath).toString();
    return true;
}
inline bool clear(QSettings &s) {
    s.remove(QStringLiteral("setup/draft"));
    s.sync();
    return s.status() == QSettings::NoError;
}
}
