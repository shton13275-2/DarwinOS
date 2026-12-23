#include "config_store.h"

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
bool parseVm(const QJsonObject &object, VmConfig *config, QString *error)
{
    VmConfig loaded;
    loaded.schemaVersion = object.value(QStringLiteral("schemaVersion")).toInt(-1);
    loaded.id = object.value(QStringLiteral("id")).toString();
    if (loaded.id.isEmpty())
        loaded.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    loaded.name = object.value(QStringLiteral("name")).toString();
    loaded.cpuCores = object.value(QStringLiteral("cpuCores")).toInt(-1);
    loaded.memoryMiB = object.value(QStringLiteral("memoryMiB")).toInt(-1);
    loaded.diskGiB = object.value(QStringLiteral("diskGiB")).toInt(-1);

    QString validationError;
    if (!loaded.isValid(&validationError)) {
        if (error)
            *error = validationError;
        return false;
    }
    *config = loaded;
    return true;
}

QJsonObject toJson(const VmConfig &config)
{
    QJsonObject object;
    object.insert(QStringLiteral("schemaVersion"), config.schemaVersion);
    object.insert(QStringLiteral("id"), config.id);
    object.insert(QStringLiteral("name"), config.name.trimmed());
    object.insert(QStringLiteral("cpuCores"), config.cpuCores);
    object.insert(QStringLiteral("memoryMiB"), config.memoryMiB);
    object.insert(QStringLiteral("diskGiB"), config.diskGiB);
    return object;
}
}

QString ConfigStore::filePath()
{
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::AppConfigLocation);
    return directory + QStringLiteral("/vm-config.json");
}

bool ConfigStore::loadAll(QList<VmConfig> *configs, QString *error)
{
    if (!configs) {
        if (error)
            *error = QStringLiteral("Internal error: configuration target is missing.");
        return false;
    }

    QFile file(filePath());
    if (!file.exists()) {
        if (error)
            *error = QStringLiteral("No VM configuration has been saved yet.");
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = QStringLiteral("The VM configuration file is invalid JSON.");
        return false;
    }

    const QJsonObject root = document.object();
    QList<VmConfig> loaded;

    // Version 1 stored one VM directly at the JSON root. Import it without
    // discarding its settings, then persist it in the version 2 collection.
    if (root.contains(QStringLiteral("name"))) {
        VmConfig legacy;
        if (!parseVm(root, &legacy, error))
            return false;
        loaded.append(legacy);
        *configs = loaded;
        return saveAll(loaded, error);
    }

    if (root.value(QStringLiteral("schemaVersion")).toInt(-1) != 2 ||
        !root.value(QStringLiteral("vms")).isArray()) {
        if (error)
            *error = QStringLiteral("Unsupported VM collection format.");
        return false;
    }

    const QJsonArray array = root.value(QStringLiteral("vms")).toArray();
    QSet<QString> ids;
    QSet<QString> names;
    for (const QJsonValue &value : array) {
        if (!value.isObject()) {
            if (error)
                *error = QStringLiteral("A VM entry is not a JSON object.");
            return false;
        }
        VmConfig config;
        if (!parseVm(value.toObject(), &config, error))
            return false;
        const QString normalizedName = config.name.trimmed().toCaseFolded();
        if (ids.contains(config.id) || names.contains(normalizedName)) {
            if (error)
                *error = QStringLiteral("VM IDs and names must be unique.");
            return false;
        }
        ids.insert(config.id);
        names.insert(normalizedName);
        loaded.append(config);
    }

    *configs = loaded;
    if (error)
        error->clear();
    return true;
}

bool ConfigStore::saveAll(const QList<VmConfig> &configs, QString *error)
{
    QSet<QString> ids;
    QSet<QString> names;
    for (const VmConfig &config : configs) {
        QString validationError;
        if (!config.isValid(&validationError)) {
            if (error)
                *error = validationError;
            return false;
        }
        const QString normalizedName = config.name.trimmed().toCaseFolded();
        if (ids.contains(config.id) || names.contains(normalizedName)) {
            if (error)
                *error = QStringLiteral("VM IDs and names must be unique.");
            return false;
        }
        ids.insert(config.id);
        names.insert(normalizedName);
    }

    const QString path = filePath();
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("Could not create the configuration directory.");
        return false;
    }

    QJsonArray array;
    for (const VmConfig &config : configs)
        array.append(toJson(config));

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 2);
    root.insert(QStringLiteral("vms"), array);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }

    if (error)
        error->clear();
    return true;
}

bool ConfigStore::load(VmConfig *config, QString *error)
{
    if (!config) {
        if (error)
            *error = QStringLiteral("Internal error: configuration target is missing.");
        return false;
    }
    QList<VmConfig> configs;
    if (!loadAll(&configs, error))
        return false;
    if (configs.isEmpty()) {
        if (error)
            *error = QStringLiteral("No VM configuration has been saved yet.");
        return false;
    }
    *config = configs.first();
    return true;
}

bool ConfigStore::save(const VmConfig &config, QString *error)
{
    return saveAll({config}, error);
}
