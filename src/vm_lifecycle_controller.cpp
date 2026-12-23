#include "vm_lifecycle_controller.h"

#include "virtualization_backend.h"

#include <QDateTime>
#include <QMetaObject>
#include <QPointer>

namespace
{
constexpr int kMaximumLogEntries = 200;
}

VmLifecycleController::VmLifecycleController(VirtualizationBackend *backend,
                                             QObject *parent)
    : QObject(parent), m_backend(backend)
{
    QList<VmRuntimeRecord> records;
    QString ignoredError;
    if (RuntimeStateStore::loadAll(&records, &ignoredError)) {
        for (const VmRuntimeRecord &record : records)
            m_records.insert(record.vmId, record);
    }
}

VmRuntimeState VmLifecycleController::stateFor(const QString &vmId) const
{
    const auto it = m_records.constFind(vmId);
    return it == m_records.cend() ? VmRuntimeState::Unknown
                                  : it->lastKnownState;
}

QString VmLifecycleController::messageFor(const QString &vmId) const
{
    const auto it = m_records.constFind(vmId);
    return it == m_records.cend() ? QString() : it->lastMessage;
}

bool VmLifecycleController::start(const VmConfig &config, QString *error)
{
    QString validationError;
    if (!config.isValid(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    if (!m_backend || !m_backend->isAvailable(&validationError)) {
        if (error) *error = validationError.isEmpty()
            ? QStringLiteral("No virtualization backend is available.")
            : validationError;
        return false;
    }

    const VmRuntimeState backendState = m_backend->state(config.id);
    if (backendState != VmRuntimeState::Stopped) {
        if (error) *error = QStringLiteral(
            "The backend must confirm that this VM is stopped before it can be started.");
        return false;
    }
    const VmRuntimeState current = stateFor(config.id);
    if (current == VmRuntimeState::Starting || current == VmRuntimeState::Stopping ||
        m_pending.contains(config.id)) {
        if (error) *error = QStringLiteral("This VM already has an active operation.");
        return false;
    }
    // Reconcile a stale UI/runtime snapshot after the backend confirms that
    // the old QEMU process has exited unexpectedly.
    if (current == VmRuntimeState::Running || current == VmRuntimeState::Error)
        setRecordState(config.id, VmRuntimeState::Stopped,
                       QStringLiteral("Backend confirmed that no VM process is running."));
    return beginOperation(config, false, error);
}

bool VmLifecycleController::stop(const QString &vmId, QString *error)
{
    QString reason;
    if (!m_backend || !m_backend->isAvailable(&reason)) {
        if (error) *error = reason.isEmpty()
            ? QStringLiteral("No virtualization backend is available.") : reason;
        return false;
    }
    if (m_pending.contains(vmId)) {
        if (error) *error = QStringLiteral("This VM already has an operation in progress.");
        return false;
    }
    // Persisted runtime state is only a recovery hint. After an app restart it
    // must never authorize a stop request without live backend confirmation.
    if (m_backend->state(vmId) != VmRuntimeState::Running) {
        if (error) *error = QStringLiteral(
            "The backend must confirm that this VM is running before it can be stopped.");
        return false;
    }
    VmConfig config;
    config.id = vmId;
    return beginOperation(config, true, error);
}

bool VmLifecycleController::beginOperation(const VmConfig &config, bool stopping,
                                           QString *error)
{
    const QString vmId = config.id;
    const quint64 operationId = m_nextOperationId++;
    m_pending.insert(vmId, PendingOperation{operationId, stopping});
    setRecordState(vmId, stopping ? VmRuntimeState::Stopping
                                  : VmRuntimeState::Starting,
                   stopping ? QStringLiteral("Stop requested.")
                            : QStringLiteral("Start requested."));

    QPointer<VmLifecycleController> guard(this);
    const auto completion = [guard, vmId, operationId, stopping](const BackendResult &result) {
        if (!guard)
            return;
        QMetaObject::invokeMethod(guard, [guard, vmId, operationId, stopping, result] {
            if (guard)
                guard->finishOperation(vmId, operationId, stopping, result);
        }, Qt::QueuedConnection);
    };

    if (stopping)
        m_backend->stopAsync(vmId, completion);
    else
        m_backend->startAsync(config, completion);

    if (error) error->clear();
    return true;
}

void VmLifecycleController::finishOperation(const QString &vmId,
                                            quint64 operationId,
                                            bool stopping,
                                            const BackendResult &result)
{
    const auto it = m_pending.find(vmId);
    if (it == m_pending.end() || it->id != operationId || it->stopping != stopping)
        return;

    m_pending.erase(it);
    const VmRuntimeState finalState = result.success
        ? (stopping ? VmRuntimeState::Stopped : VmRuntimeState::Running)
        : VmRuntimeState::Error;
    setRecordState(vmId, finalState, result.message);
}

void VmLifecycleController::setRecordState(const QString &vmId,
                                           VmRuntimeState state,
                                           const QString &message)
{
    VmRuntimeRecord &record = m_records[vmId];
    record.vmId = vmId;
    record.lastKnownState = state;
    record.lastTransitionUtc =
        QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    record.lastMessage = message.left(2048);
    record.recentLog.append(record.lastTransitionUtc + QStringLiteral(" ") +
                            record.lastMessage);
    while (record.recentLog.size() > kMaximumLogEntries)
        record.recentLog.removeFirst();

    QString persistenceError;
    if (!persist(&persistenceError))
        emit persistenceFailed(vmId, persistenceError);
    emit runtimeChanged(vmId, state, record.lastMessage);
}

bool VmLifecycleController::persist(QString *error)
{
    QList<VmRuntimeRecord> records;
    records.reserve(m_records.size());
    for (auto it = m_records.cbegin(); it != m_records.cend(); ++it)
        records.append(it.value());
    return RuntimeStateStore::saveAll(records, error);
}
