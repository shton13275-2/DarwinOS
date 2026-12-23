#pragma once

#include "runtime_state.h"

#include <QObject>
#include <QHash>

class VirtualizationBackend;

class VmLifecycleController final : public QObject
{
    Q_OBJECT

public:
    explicit VmLifecycleController(VirtualizationBackend *backend,
                                   QObject *parent = nullptr);

    VmRuntimeState stateFor(const QString &vmId) const;
    QString messageFor(const QString &vmId) const;
    bool start(const VmConfig &config, QString *error = nullptr);
    bool stop(const QString &vmId, QString *error = nullptr);

signals:
    void runtimeChanged(const QString &vmId, VmRuntimeState state,
                        const QString &message);
    void persistenceFailed(const QString &vmId, const QString &error);

private:
    struct PendingOperation
    {
        quint64 id = 0;
        bool stopping = false;
    };

    bool beginOperation(const VmConfig &config, bool stopping, QString *error);
    void finishOperation(const QString &vmId, quint64 operationId,
                         bool stopping, const BackendResult &result);
    void setRecordState(const QString &vmId, VmRuntimeState state,
                        const QString &message);
    bool persist(QString *error = nullptr);

    VirtualizationBackend *m_backend = nullptr;
    QHash<QString, VmRuntimeRecord> m_records;
    QHash<QString, PendingOperation> m_pending;
    quint64 m_nextOperationId = 1;
};
