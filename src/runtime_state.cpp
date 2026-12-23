#include "runtime_state.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

namespace
{
constexpr int kSchemaVersion = 1;
constexpr int kMaximumLogEntries = 200;

bool isActiveState(VmRuntimeState state)
{
    return state == VmRuntimeState::Starting ||
           state == VmRuntimeState::Running ||
           state == VmRuntimeState::Stopping;
}

QString normalizedMessage(const QString &message)
{
    return message.left(2048);
}
}

QString RuntimeStateStore::filePath()
{
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::AppConfigLocation);
    return directory + QStringLiteral("/vm-runtime.json");
}

QString RuntimeStateStore::stateToString(VmRuntimeState state)
{
    switch (state) {
    case VmRuntimeState::Unknown: return QStringLiteral("unknown");
    case VmRuntimeState::Unsupported: return QStringLiteral("unsupported");
    case VmRuntimeState::Stopped: return QStringLiteral("stopped");
    case VmRuntimeState::Starting: return QStringLiteral("starting");
    case VmRuntimeState::Running: return QStringLiteral("running");
    case VmRuntimeState::Stopping: return QStringLiteral("stopping");
    case VmRuntimeState::Error: return QStringLiteral("error");
    }
    return QStringLiteral("unknown");
}

VmRuntimeState RuntimeStateStore::stateFromString(const QString &value)
{
    if (value == QStringLiteral("unsupported")) return VmRuntimeState::Unsupported;
    if (value == QStringLiteral("stopped")) return VmRuntimeState::Stopped;
    if (value == QStringLiteral("starting")) return VmRuntimeState::Starting;
    if (value == QStringLiteral("running")) return VmRuntimeState::Running;
    if (value == QStringLiteral("stopping")) return VmRuntimeState::Stopping;
    if (value == QStringLiteral("error")) return VmRuntimeState::Error;
    return VmRuntimeState::Unknown;
}

bool RuntimeStateStore::loadAll(QList<VmRuntimeRecord> *records, QString *error)
{
    if (!records) {
        if (error) *error = QStringLiteral("Runtime record target is missing.");
        return false;
    }

    QFile file(filePath());
    if (!file.exists()) {
        records->clear();
        if (error) error->clear();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = file.errorString();
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) *error = QStringLiteral("The VM runtime file is invalid JSON.");
        return false;
    }

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(-1) != kSchemaVersion ||
        !root.value(QStringLiteral("vms")).isArray()) {
        if (error) *error = QStringLiteral("Unsupported VM runtime file format.");
        return false;
    }

    QList<VmRuntimeRecord> loaded;
    QSet<QString> ids;
    const QJsonArray array = root.value(QStringLiteral("vms")).toArray();
    for (const QJsonValue &value : array) {
        if (!value.isObject()) {
            if (error) *error = QStringLiteral("A runtime entry is not a JSON object.");
            return false;
        }

        const QJsonObject object = value.toObject();
        VmRuntimeRecord record;
        record.vmId = object.value(QStringLiteral("vmId")).toString().trimmed();
        if (record.vmId.isEmpty() || ids.contains(record.vmId)) {
            if (error) *error = QStringLiteral("Runtime VM IDs must be present and unique.");
            return false;
        }
        ids.insert(record.vmId);

        const VmRuntimeState storedState =
            stateFromString(object.value(QStringLiteral("lastKnownState")).toString());
        // A persisted process state cannot prove that the process survived a crash.
        record.lastKnownState = isActiveState(storedState)
            ? VmRuntimeState::Unknown : storedState;
        record.lastTransitionUtc =
            object.value(QStringLiteral("lastTransitionUtc")).toString();
        record.lastMessage = normalizedMessage(
            object.value(QStringLiteral("lastMessage")).toString());

        const QJsonArray log = object.value(QStringLiteral("recentLog")).toArray();
        const int first = qMax(0, log.size() - kMaximumLogEntries);
        for (int i = first; i < log.size(); ++i) {
            if (log.at(i).isString())
                record.recentLog.append(log.at(i).toString().left(2048));
        }
        loaded.append(record);
    }

    *records = loaded;
    if (error) error->clear();
    return true;
}

bool RuntimeStateStore::saveAll(const QList<VmRuntimeRecord> &records, QString *error)
{
    QSet<QString> ids;
    QJsonArray array;
    for (const VmRuntimeRecord &record : records) {
        const QString id = record.vmId.trimmed();
        if (id.isEmpty() || ids.contains(id)) {
            if (error) *error = QStringLiteral("Runtime VM IDs must be present and unique.");
            return false;
        }
        ids.insert(id);

        QJsonObject object;
        object.insert(QStringLiteral("vmId"), id);
        object.insert(QStringLiteral("lastKnownState"), stateToString(record.lastKnownState));
        object.insert(QStringLiteral("lastTransitionUtc"), record.lastTransitionUtc);
        object.insert(QStringLiteral("lastMessage"), normalizedMessage(record.lastMessage));

        QJsonArray log;
        const int first = qMax(0, record.recentLog.size() - kMaximumLogEntries);
        for (int i = first; i < record.recentLog.size(); ++i)
            log.append(record.recentLog.at(i).left(2048));
        object.insert(QStringLiteral("recentLog"), log);
        array.append(object);
    }

    const QString path = filePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error) *error = QStringLiteral("Could not create the runtime state directory.");
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), kSchemaVersion);
    root.insert(QStringLiteral("savedAtUtc"),
                QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    root.insert(QStringLiteral("vms"), array);

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    if (file.write(payload) != payload.size()) {
        if (error) *error = file.errorString().isEmpty()
            ? QStringLiteral("Could not write the complete VM runtime state.")
            : file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    if (error) error->clear();
    return true;
}
