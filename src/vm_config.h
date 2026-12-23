#pragma once

#include <QString>

struct VmConfig
{
    int schemaVersion = 1;
    QString name = QStringLiteral("macOS VM");
    int cpuCores = 4;
    int memoryMiB = 8192;
    int diskGiB = 64;

    bool isValid(QString *error = nullptr) const;
};

