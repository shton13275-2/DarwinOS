#pragma once

#include <QString>
#include <QUuid>

struct VmConfig
{
    int schemaVersion = 1;
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString name = QStringLiteral("macOS VM");
    int cpuCores = 4;
    int memoryMiB = 8192;
    int diskGiB = 64;
    QString ovmfCodePath;
    QString ovmfVarsPath;
    QString openCoreDiskPath;
    QString systemDiskPath;
    QString installerIsoPath;

    bool isValid(QString *error = nullptr) const;
};
