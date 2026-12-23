#pragma once

#include "vm_config.h"

#include <QList>
#include <QString>

class ConfigStore
{
public:
    static QString filePath();
    static bool loadAll(QList<VmConfig> *configs, QString *error = nullptr);
    static bool saveAll(const QList<VmConfig> &configs, QString *error = nullptr);

    // Compatibility helpers for callers that only need one VM.
    static bool load(VmConfig *config, QString *error = nullptr);
    static bool save(const VmConfig &config, QString *error = nullptr);
};
