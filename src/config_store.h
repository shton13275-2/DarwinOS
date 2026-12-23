#pragma once

#include "vm_config.h"

#include <QString>

class ConfigStore
{
public:
    static QString filePath();
    static bool load(VmConfig *config, QString *error = nullptr);
    static bool save(const VmConfig &config, QString *error = nullptr);
};
