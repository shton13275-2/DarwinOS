#include "config_store.h"
#include "vm_config.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QtTest>

class VmConfigTests final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setApplicationName(QStringLiteral("DarwinOSLiteTests"));
        QCoreApplication::setOrganizationName(QStringLiteral("DarwinOS"));
        QStandardPaths::setTestModeEnabled(true);
    }

    void defaultConfigurationIsValid()
    {
        const VmConfig config;
        QString error;

        QVERIFY2(config.isValid(&error), qPrintable(error));
        QCOMPARE(config.schemaVersion, 1);
        QCOMPARE(config.name, QStringLiteral("macOS VM"));
    }

    void rejectsInvalidValues()
    {
        VmConfig config;
        QString error;

        config.name = QStringLiteral("   ");
        QVERIFY(!config.isValid(&error));
        QVERIFY(!error.isEmpty());

        config = VmConfig{};
        config.cpuCores = 0;
        QVERIFY(!config.isValid(&error));

        config = VmConfig{};
        config.memoryMiB = 512;
        QVERIFY(!config.isValid(&error));

        config = VmConfig{};
        config.diskGiB = 8;
        QVERIFY(!config.isValid(&error));

        config = VmConfig{};
        config.schemaVersion = 99;
        QVERIFY(!config.isValid(&error));
    }

    void savesAndLoadsConfiguration()
    {
        VmConfig expected;
        expected.name = QStringLiteral("Test macOS VM");
        expected.cpuCores = 6;
        expected.memoryMiB = 12288;
        expected.diskGiB = 128;

        QString error;
        QVERIFY2(ConfigStore::save(expected, &error), qPrintable(error));

        VmConfig actual;
        QVERIFY2(ConfigStore::load(&actual, &error), qPrintable(error));
        QCOMPARE(actual.schemaVersion, expected.schemaVersion);
        QCOMPARE(actual.name, expected.name);
        QCOMPARE(actual.cpuCores, expected.cpuCores);
        QCOMPARE(actual.memoryMiB, expected.memoryMiB);
        QCOMPARE(actual.diskGiB, expected.diskGiB);
    }

    void refusesToSaveInvalidConfiguration()
    {
        VmConfig invalid;
        invalid.cpuCores = 0;

        QString error;
        QVERIFY(!ConfigStore::save(invalid, &error));
        QVERIFY(!error.isEmpty());
    }

    void rejectsMalformedConfigurationFile()
    {
        const QString path = ConfigStore::filePath();
        const QFileInfo info(path);
        QVERIFY(QDir().mkpath(info.absolutePath()));

        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("{ this is not valid JSON");
        file.close();

        VmConfig config;
        QString error;
        QVERIFY(!ConfigStore::load(&config, &error));
        QVERIFY(!error.isEmpty());

        file.remove();
    }
};

QTEST_GUILESS_MAIN(VmConfigTests)

#include "vm_config_tests.moc"
