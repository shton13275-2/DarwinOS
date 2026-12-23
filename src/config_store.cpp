#include "config_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

QString ConfigStore::filePath()
{
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::AppConfigLocation);
    return directory + QStringLiteral("/vm-config.json");
}

bool ConfigStore::load(VmConfig *config, QString *error)
{
    if (!config) {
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

    const QJsonObject object = document.object();
    VmConfig loaded;
    loaded.schemaVersion = object.value(QStringLiteral("schemaVersion")).toInt(-1);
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
    if (error)
        error->clear();
    return true;
}

bool ConfigStore::save(const VmConfig &config, QString *error)
{
    QString validationError;
    if (!config.isValid(&validationError)) {
        if (error)
            *error = validationError;
        return false;
    }

    const QString path = filePath();
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("Could not create the configuration directory.");
        return false;
    }

    QJsonObject object;
    object.insert(QStringLiteral("schemaVersion"), config.schemaVersion);
    object.insert(QStringLiteral("name"), config.name.trimmed());
    object.insert(QStringLiteral("cpuCores"), config.cpuCores);
    object.insert(QStringLiteral("memoryMiB"), config.memoryMiB);
    object.insert(QStringLiteral("diskGiB"), config.diskGiB);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }

    if (error)
        error->clear();
    return true;
}
