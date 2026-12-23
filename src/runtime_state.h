#pragma once

#include "virtualization_backend.h"

#include <QStringList>

struct VmRuntimeRecord
{
    QString vmId;
    VmRuntimeState lastKnownState = VmRuntimeState::Unknown;
    QString lastTransitionUtc;
    QString lastMessage;
    QStringList recentLog;
};

class RuntimeStateStore
{
public:
    static QString filePath();
    static bool loadAll(QList<VmRuntimeRecord> *records, QString *error = nullptr);
    static bool saveAll(const QList<VmRuntimeRecord> &records, QString *error = nullptr);

    static VmRuntimeState stateFromString(const QString &value);
    static QString stateToString(VmRuntimeState state);
};
