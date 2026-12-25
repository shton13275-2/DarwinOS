#include "config_store.h"
#include "vm_config.h"
#include "setup_draft.h"
#include "qemu_installation.h"
#include "virtualization_backend.h"
#include "runtime_state.h"
#include "vm_lifecycle_controller.h"
#include "host_capabilities.h"
#include "qemu_backend.h"
#include "qemu_asset_provisioner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <cstdio>
#include <QHash>
#include <utility>

class FakeBackend final : public VirtualizationBackend
{
public:
    QString id() const override { return QStringLiteral("fake"); }
    QString displayName() const override { return QStringLiteral("Fake backend"); }
    bool isAvailable(QString *reason = nullptr) const override
    {
        if (reason) reason->clear();
        return true;
    }
    VmRuntimeState state(const QString &vmId) const override
    {
        return states.value(vmId, VmRuntimeState::Stopped);
    }
    void startAsync(const VmConfig &config, Completion completion) override
    {
        lastConfig = config;
        lastStartCompletion = completion;
        pendingStart = std::move(completion);
    }
    void stopAsync(const QString &vmId, Completion completion) override
    {
        pendingVmId = vmId;
        pendingStop = std::move(completion);
    }
    void completeStart(bool success = true)
    {
        states.insert(lastConfig.id, success ? VmRuntimeState::Running : VmRuntimeState::Stopped);
        auto callback = std::move(pendingStart);
        if (callback) callback({success, success ? QStringLiteral("Started")
                                                  : QStringLiteral("Start failed")});
    }
    void completeStop(bool success = true)
    {
        states.insert(pendingVmId, success ? VmRuntimeState::Stopped : VmRuntimeState::Running);
        auto callback = std::move(pendingStop);
        if (callback) callback({success, success ? QStringLiteral("Stopped")
                                                  : QStringLiteral("Stop failed")});
    }

    VmConfig lastConfig;
    QString pendingVmId;
    Completion pendingStart;
    Completion lastStartCompletion;
    Completion pendingStop;
    QHash<QString, VmRuntimeState> states;
};


class VmConfigTests final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        std::fprintf(stderr, "[TEST-SLOT] initTestCase\n");
        std::fflush(stderr);
        QCoreApplication::setApplicationName(QStringLiteral("DarwinOSLiteTests"));
        QCoreApplication::setOrganizationName(QStringLiteral("DarwinOS"));
        QStandardPaths::setTestModeEnabled(true);
    }

    // Keep each test independent even when an earlier assertion fails.
    void init()
    {
        std::fprintf(stderr, "[TEST-SLOT] init\n");
        std::fflush(stderr);
        QFile::remove(ConfigStore::filePath());
        QDir(RuntimeStateStore::filePath()).removeRecursively();
        QFile::remove(RuntimeStateStore::filePath());
    }

    void cleanup()
    {
        std::fprintf(stderr, "[TEST-SLOT] cleanup\n");
        std::fflush(stderr);
        QFile::remove(ConfigStore::filePath());
        QFile::remove(RuntimeStateStore::filePath());
    }

    void hostCpuCapabilitiesAppearInDiagnosticSummary()
    {
        HostCapabilities capabilities;
        capabilities.operatingSystem = QStringLiteral("Windows 11");
        capabilities.isWindows = true;
        capabilities.architecture = QStringLiteral("x86_64");
        capabilities.cpuModel = QStringLiteral("Intel(R) Core(TM) i5");
        capabilities.cpuFeatureProbeAvailable = true;
        capabilities.cpuSse42 = true;
        capabilities.cpuAvx = true;
        capabilities.cpuAvx2 = false;
        capabilities.qemuAvailable = true;
        capabilities.qemuVersion = QStringLiteral("QEMU test build");
        capabilities.qemuCpuHelp = QStringLiteral(
            "Available CPUs:\n x86 486\n x86 Haswell\n x86 Skylake-Client");

        const QString summary = capabilities.summary();
        QVERIFY(summary.contains(QStringLiteral("\nCPU model:")));
        QVERIFY(!summary.contains(QStringLiteral("\\nCPU model:")));
        QVERIFY(summary.contains(QStringLiteral("Intel(R) Core(TM) i5")));
        QVERIFY(summary.contains(QStringLiteral("SSE4.2=available")));
        QVERIFY(summary.contains(QStringLiteral("AVX=available")));
        QVERIFY(summary.contains(QStringLiteral("AVX2=not exposed to Windows")));
        QVERIFY(summary.contains(QStringLiteral("QEMU CPU model list (first 12 lines):")));
        QVERIFY(summary.contains(QStringLiteral("x86 Haswell")));
    }

    void hostCpuCapabilitiesReportUnknownWhenProbeIsUnavailable()
    {
        HostCapabilities capabilities;
        capabilities.operatingSystem = QStringLiteral("Windows on ARM");
        capabilities.isWindows = true;
        capabilities.architecture = QStringLiteral("arm64");
        capabilities.cpuModel = QStringLiteral("unavailable");
        capabilities.cpuFeatureProbeAvailable = false;
        capabilities.cpuSse42 = false;
        capabilities.cpuAvx = false;
        capabilities.cpuAvx2 = false;

        const QString summary = capabilities.summary();
        QVERIFY(summary.contains(QStringLiteral("Windows-visible CPU features: unknown")));
        QVERIFY(!summary.contains(QStringLiteral("SSE4.2=not exposed to Windows")));
        QVERIFY(!summary.contains(QStringLiteral("AVX=not exposed to Windows")));
        QVERIFY(!summary.contains(QStringLiteral("AVX2=not exposed to Windows")));
    }

    void qemuInstallationProcessCompletion()
    {
        for (const int expectedCode : {0, 7}) {
            QProcess process;
            process.setProcessChannelMode(QProcess::MergedChannels);
            QemuInstallation::State state;
            QByteArray output;
            bool completed = false;
            bool success = false;
            int actualCode = -1;
            QObject::connect(&process, &QProcess::readyRead, &process, [&] {
                QemuInstallation::appendOutput(output, process.readAll());
            });
            QObject::connect(&process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                &process, [&](int code, QProcess::ExitStatus status) {
                    QemuInstallation::appendOutput(output, process.readAll());
                    actualCode = code;
                    success = QemuInstallation::succeeded(code, status);
                    completed = state.finish();
                });
            QVERIFY(state.begin());
            process.start(QCoreApplication::applicationFilePath(),
                {QStringLiteral("--installer-test-fixture"), QString::number(expectedCode)});
            QTRY_VERIFY_WITH_TIMEOUT(completed, 10000);
            QCOMPARE(actualCode, expectedCode);
            QCOMPARE(success, expectedCode == 0);
            QVERIFY(!state.running());
            QVERIFY(output.contains("fixture stdout"));
            QVERIFY(output.contains("fixture stderr"));
        }
    }

    void qemuInstallationProcessFailureAndRetry()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QemuInstallation::State state;
        QProcess process;
        QSignalSpy errors(&process, &QProcess::errorOccurred);
        int recovered = 0;
        QObject::connect(&process, &QProcess::errorOccurred, &process,
            [&](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart && state.finish())
                    ++recovered;
            });
        for (int attempt = 1; attempt <= 2; ++attempt) {
            QVERIFY(state.begin());
            QVERIFY(!state.begin());
            process.start(dir.filePath(QStringLiteral("nonexistent-installer.exe")), QStringList{});
            QTRY_COMPARE_WITH_TIMEOUT(recovered, attempt, 5000);
            QCOMPARE(errors.size(), attempt);
            QVERIFY(!state.running());
            QCOMPARE(process.state(), QProcess::NotRunning);
        }
    }

    void qemuInstallationOutputLimit()
    {
        QByteArray output;
        QemuInstallation::appendOutput(output, QByteArray("first"));
        QCOMPARE(output, QByteArray("first"));
        QemuInstallation::appendOutput(output, QByteArray(64 * 1024, 'x'));
        QCOMPARE(output, QByteArray(64 * 1024, 'x'));
        QemuInstallation::appendOutput(output, QByteArray("tail"));
        QCOMPARE(output.size(), qsizetype(64 * 1024));
        QVERIFY(output.endsWith("tail"));
    }

    void qemuInstallationState()
    {
        QemuInstallation::State state;
        QVERIFY(!state.running());
        QVERIFY(!state.finish());
        QVERIFY(state.begin());
        QVERIFY(state.running());
        QVERIFY(!state.begin());
        QVERIFY(state.finish());
        QVERIFY(!state.running());
        QVERIFY(!state.finish());
        QVERIFY(state.begin());
        QVERIFY(state.finish());
    }

    void qemuInstallationPolicy()
    {
        const QStringList expected{QStringLiteral("install"), QStringLiteral("--id"),
            QStringLiteral("SoftwareFreedomConservancy.QEMU"), QStringLiteral("--exact"),
            QStringLiteral("--source"), QStringLiteral("winget"), QStringLiteral("--interactive")};
        QCOMPARE(QemuInstallation::arguments(), expected);
        QVERIFY(QemuInstallation::succeeded(0, QProcess::NormalExit));
        QVERIFY(!QemuInstallation::succeeded(1, QProcess::NormalExit));
        QVERIFY(!QemuInstallation::succeeded(-1, QProcess::NormalExit));
        QVERIFY(!QemuInstallation::succeeded(0, QProcess::CrashExit));
        QVERIFY(!QemuInstallation::succeeded(1, QProcess::CrashExit));
    }

    void setupDraftRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("draft.ini"));
        VmConfig original;
        original.name = QStringLiteral("Draft VM");
        original.cpuCores = 4;
        original.memoryMiB = 4096;
        original.diskGiB = 128;
        original.ovmfCodePath = QStringLiteral("code.fd");
        original.ovmfVarsPath = QStringLiteral("vars.fd");
        original.openCoreDiskPath = QStringLiteral("boot.img");
        original.systemDiskPath = QStringLiteral("system.qcow2");
        original.installerIsoPath = QStringLiteral("installer.iso");
        {
            QSettings settings(path, QSettings::IniFormat);
            QVERIFY(!SetupDraft::exists(settings));
            QVERIFY(SetupDraft::save(settings, original));
        }
        QSettings settings(path, QSettings::IniFormat);
        VmConfig restored;
        QVERIFY(SetupDraft::restore(settings, restored));
        QCOMPARE(restored.id, original.id);
        QCOMPARE(restored.name, original.name);
        QCOMPARE(restored.cpuCores, original.cpuCores);
        QCOMPARE(restored.memoryMiB, original.memoryMiB);
        QCOMPARE(restored.diskGiB, original.diskGiB);
        QCOMPARE(restored.ovmfCodePath, original.ovmfCodePath);
        QCOMPARE(restored.ovmfVarsPath, original.ovmfVarsPath);
        QCOMPARE(restored.openCoreDiskPath, original.openCoreDiskPath);
        QCOMPARE(restored.systemDiskPath, original.systemDiskPath);
        QCOMPARE(restored.installerIsoPath, original.installerIsoPath);
        QVERIFY(SetupDraft::clear(settings));
        QVERIFY(!SetupDraft::exists(settings));
        QVERIFY(!SetupDraft::restore(settings, restored));
    }

    void setupDraftRejectsInvalidId()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath(QStringLiteral("draft.ini")), QSettings::IniFormat);
        settings.setValue(QStringLiteral("setup/draft/present"), true);
        settings.setValue(QStringLiteral("setup/draft/id"), QStringLiteral("invalid"));
        VmConfig target;
        const QString originalId = target.id;
        QVERIFY(!SetupDraft::restore(settings, target));
        QCOMPARE(target.id, originalId);
    }

    void setupDraftOverwriteAndDiscardPreserveAssets()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath(QStringLiteral("draft.ini")), QSettings::IniFormat);
        settings.setValue(QStringLiteral("setup/skipAutomaticPrompt"), true);
        VmConfig original;
        original.systemDiskPath = dir.filePath(QStringLiteral("system.qcow2"));
        QFile disk(original.systemDiskPath);
        QVERIFY(disk.open(QIODevice::WriteOnly));
        QCOMPARE(disk.write("fixture"), qint64(7));
        disk.close();
        QVERIFY(SetupDraft::save(settings, original));
        original.name = QStringLiteral("Updated draft");
        original.cpuCores = 8;
        QVERIFY(SetupDraft::save(settings, original));
        VmConfig restored;
        QVERIFY(SetupDraft::restore(settings, restored));
        QCOMPARE(restored.name, original.name);
        QCOMPARE(restored.cpuCores, original.cpuCores);
        QCOMPARE(restored.systemDiskPath, original.systemDiskPath);
        QVERIFY(SetupDraft::clear(settings));
        QVERIFY(SetupDraft::clear(settings));
        QVERIFY(!SetupDraft::exists(settings));
        QVERIFY(settings.value(QStringLiteral("setup/skipAutomaticPrompt")).toBool());
        QVERIFY(disk.open(QIODevice::ReadOnly));
        QCOMPARE(disk.readAll(), QByteArray("fixture"));
    }

    void qemuBackendRefreshesIdleExecutable()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString missing = directory.filePath(QStringLiteral("missing-qemu"));
        const QString present = directory.filePath(QStringLiteral("qemu-fixture"));
        QFile fixture(present);
        QVERIFY(fixture.open(QIODevice::WriteOnly));
        QCOMPARE(fixture.write("fixture"), qint64(7));
        fixture.close();

        QemuBackend backend(missing);
        QString reason;
        QVERIFY(!backend.isAvailable(&reason));
        QVERIFY(!reason.isEmpty());
        QVERIFY(backend.refreshExecutable(present));
        QVERIFY(backend.isAvailable(&reason));
        QVERIFY(reason.isEmpty());
        QVERIFY(backend.refreshExecutable(QString()));
        QVERIFY(!backend.isAvailable(&reason));
        QVERIFY(!reason.isEmpty());
        QVERIFY(backend.refreshExecutable(missing));
        QVERIFY(!backend.isAvailable());
    }

    void qemuBackendAcceptsOnlyPlatformAccelerators()
    {
        QemuBackend backend(QStringLiteral("unused"));

#ifdef Q_OS_WIN
        backend.setAccelerator(QStringLiteral("kvm"));
        QCOMPARE(backend.displayName(), QStringLiteral("QEMU (TCG)"));
        backend.setAccelerator(QStringLiteral("whpx"));
        QCOMPARE(backend.displayName(), QStringLiteral("QEMU (WHPX)"));
#elif defined(Q_OS_LINUX)
        backend.setAccelerator(QStringLiteral("whpx"));
        QCOMPARE(backend.displayName(), QStringLiteral("QEMU (TCG)"));
        backend.setAccelerator(QStringLiteral("kvm"));
        QCOMPARE(backend.displayName(), QStringLiteral("QEMU (KVM)"));
#else
        backend.setAccelerator(QStringLiteral("kvm"));
        QCOMPARE(backend.displayName(), QStringLiteral("QEMU (TCG)"));
        backend.setAccelerator(QStringLiteral("tcg"));
        QCOMPARE(backend.displayName(), QStringLiteral("QEMU (TCG)"));
#endif
    }

    void qemuArgumentsArePassedAsSeparateValues()
    {
        const VmConfig config;
        const QStringList args = QemuBackend::buildArguments(config, QStringLiteral("whpx"));
        const int nameIndex = args.indexOf(QStringLiteral("-name"));
        const int accelIndex = args.indexOf(QStringLiteral("-accel"));
        QVERIFY(nameIndex >= 0);
        QVERIFY(accelIndex >= 0);
        QCOMPARE(args.at(nameIndex + 1), config.name);
        QCOMPARE(args.at(accelIndex + 1), QStringLiteral("whpx"));
        const int cpuIndex = args.indexOf(QStringLiteral("-cpu"));
        QVERIFY(cpuIndex >= 0);
        QCOMPARE(args.at(cpuIndex + 1), QStringLiteral("Haswell-noTSX"));
        const int smpIndex = args.indexOf(QStringLiteral("-smp"));
        QVERIFY(smpIndex >= 0);
        QCOMPARE(args.at(smpIndex + 1),
                 QStringLiteral("cpus=6,sockets=1,cores=6,threads=1"));
        QVERIFY(args.contains(QStringLiteral("-qmp")));
        QVERIFY(args.contains(QStringLiteral("stdio")));
        QVERIFY(args.contains(QStringLiteral("-display")));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("-display")) + 1), QStringLiteral("none"));
        QVERIFY(!args.contains(QStringLiteral("-netdev")));
        QVERIFY(!args.contains(QStringLiteral("e1000-82545em,netdev=net0")));
    }

    void qemuExitDiagnosticsIncludeExitStatusAndStandardError()
    {
        const QString normal = QemuBackend::formatProcessExitDiagnostic(
            1, QProcess::NormalExit, QStringLiteral("Could not open OVMF_CODE.fd"));
        QVERIFY(normal.contains(QStringLiteral("exit code 1")));
        QVERIFY(normal.contains(QStringLiteral("normal exit")));
        QVERIFY(normal.contains(QStringLiteral("Could not open OVMF_CODE.fd")));

        const QString crash = QemuBackend::formatProcessExitDiagnostic(
            0, QProcess::CrashExit, QStringLiteral("WHPX: failed to initialize"));
        QVERIFY(crash.contains(QStringLiteral("crash")));
        QVERIFY(crash.contains(QStringLiteral("WHPX: failed to initialize")));

        const QString withoutDetails = QemuBackend::formatProcessExitDiagnostic(
            2, QProcess::NormalExit, QString());
        QVERIFY(withoutDetails.contains(QStringLiteral("exit code 2")));
        QVERIFY(!withoutDetails.contains(QStringLiteral("QEMU stderr:")));
    }

    void qemuBootAssetsAreAddedToArguments()
    {
        VmConfig config;
        QemuBootAssets assets;
        assets.ovmfCode = QStringLiteral("C:/VM/OVMF_CODE.fd");
        assets.ovmfVars = QStringLiteral("C:/VM/OVMF_VARS.fd");
        assets.openCoreDisk = QStringLiteral("C:/VM/OpenCore.raw");
        assets.systemDisk = QStringLiteral("C:/VM/macOS.qcow2");
        assets.installerIso = QStringLiteral("C:/VM/Install macOS.iso");
        const QStringList args = QemuBackend::buildArguments(config, QStringLiteral("whpx"), assets);
        QVERIFY(args.contains(QStringLiteral("-display")));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("-display")) + 1), QStringLiteral("default"));
        QVERIFY(args.contains(QStringLiteral("-vga")));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("-vga")) + 1), QStringLiteral("std"));
        QVERIFY(args.contains(QStringLiteral("qemu-xhci,id=usb")));
        QVERIFY(args.contains(QStringLiteral("usb-kbd,bus=usb.0")));
        QVERIFY(args.contains(QStringLiteral("usb-tablet,bus=usb.0")));
        QVERIFY(!args.contains(QStringLiteral("isa-applesmc")));
        QVERIFY(!args.contains(QStringLiteral("ich9-ahci,id=sata")));
        const int netdevIndex = args.indexOf(QStringLiteral("-netdev"));
        QVERIFY(netdevIndex >= 0);
        QCOMPARE(args.at(netdevIndex + 1), QStringLiteral("user,id=net0"));
        const int nicIndex = args.indexOf(QStringLiteral("-device"), netdevIndex + 2);
        QVERIFY(nicIndex >= 0);
        QCOMPARE(args.at(nicIndex + 1), QStringLiteral("e1000-82545em,netdev=net0"));
        QVERIFY(args.contains(QStringLiteral("if=pflash,format=raw,unit=0,readonly=on,file=C:/VM/OVMF_CODE.fd")));
        QVERIFY(args.contains(QStringLiteral("if=pflash,format=raw,unit=1,file=C:/VM/OVMF_VARS.fd")));
        QVERIFY(args.contains(QStringLiteral("if=none,id=opencore,format=raw,readonly=on,file=C:/VM/OpenCore.raw")));
        QVERIFY(args.contains(QStringLiteral("if=none,id=system,format=qcow2,file=C:/VM/macOS.qcow2")));
        QVERIFY(args.contains(QStringLiteral("ide-hd,bus=ide.2,drive=opencore,bootindex=1")));
        QVERIFY(args.contains(QStringLiteral("if=none,id=installer,media=cdrom,readonly=on,format=raw,file=C:/VM/Install macOS.iso")));
        QVERIFY(args.contains(QStringLiteral("ide-cd,bus=ide.1,drive=installer,bootindex=2")));
        QVERIFY(args.contains(QStringLiteral("ide-hd,bus=ide.3,drive=system,bootindex=3")));
    }

    void qemuVhdxRecoveryDiskUsesVhdxFormat()
    {
        VmConfig config;
        QemuBootAssets assets;
        assets.ovmfCode = QStringLiteral("C:/VM/OVMF_CODE.fd");
        assets.ovmfVars = QStringLiteral("C:/VM/OVMF_VARS.fd");
        assets.openCoreDisk = QStringLiteral("C:/VM/OpenCore-Recovery.vhdx");
        assets.systemDisk = QStringLiteral("C:/VM/macOS.qcow2");

        const QStringList args =
            QemuBackend::buildArguments(config, QStringLiteral("tcg"), assets);
        QVERIFY(args.contains(QStringLiteral(
            "if=none,id=opencore,format=vhdx,readonly=on,file=C:/VM/OpenCore-Recovery.vhdx")));
        QVERIFY(args.contains(QStringLiteral(
            "ide-hd,bus=ide.2,drive=opencore,bootindex=1")));
        QVERIFY(args.contains(QStringLiteral(
            "ide-hd,bus=ide.3,drive=system,bootindex=2")));
        QVERIFY(!args.contains(QStringLiteral("id=installer")));
        QVERIFY(args.contains(QStringLiteral("-boot")));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("-boot")) + 1),
                 QStringLiteral("menu=on"));
    }

    void qemuInstallerIsoIsOptionalAndValidatedWhenProvided()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto makeFile = [&directory](const QString &name) {
            const QString path = directory.filePath(name);
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly))
                return QString();
            file.write("test");
            file.close();
            return path;
        };

        QemuBootAssets assets;
        assets.ovmfCode = makeFile(QStringLiteral("OVMF_CODE.fd"));
        assets.ovmfVars = makeFile(QStringLiteral("OVMF_VARS.fd"));
        assets.openCoreDisk = makeFile(QStringLiteral("OpenCore.raw"));
        assets.systemDisk = makeFile(QStringLiteral("system.qcow2"));
        QVERIFY(!assets.ovmfCode.isEmpty());
        QVERIFY(!assets.ovmfVars.isEmpty());
        QVERIFY(!assets.openCoreDisk.isEmpty());
        QVERIFY(!assets.systemDisk.isEmpty());

        QString reason;
        QVERIFY2(assets.isValid(&reason), qPrintable(reason));
        VmConfig config;
        QStringList args = QemuBackend::buildArguments(config, QStringLiteral("tcg"), assets);
        QVERIFY(args.contains(QStringLiteral("ide-hd,bus=ide.3,drive=system,bootindex=2")));
        QVERIFY(!args.contains(QStringLiteral("ide-cd,bus=ide.1,drive=installer,bootindex=2")));

        assets.installerIso = directory.filePath(QStringLiteral("missing-installer.iso"));
        QVERIFY(!assets.isValid(&reason));
        QVERIFY(reason.contains(QStringLiteral("Installer ISO")));

        assets.installerIso = makeFile(QStringLiteral("empty-installer.iso"));
        QFile emptyIso(assets.installerIso);
        QVERIFY(emptyIso.open(QIODevice::WriteOnly | QIODevice::Truncate));
        emptyIso.close();
        QVERIFY(!assets.isValid(&reason));
        QVERIFY(reason.contains(QStringLiteral("Installer ISO")));
        QVERIFY(reason.contains(QStringLiteral("empty or unreadable")));

        QemuBootAssets incomplete;
        incomplete.installerIso = makeFile(QStringLiteral("standalone-installer.iso"));
        QVERIFY(!incomplete.isValid(&reason));
        QVERIFY(reason.contains(QStringLiteral("requires OVMF")));
    }

    void qemuBootAssetsRejectMissingFiles()
    {
        QemuBootAssets assets;
        assets.ovmfCode = QStringLiteral("C:/missing/OVMF_CODE.fd");
        assets.ovmfVars = QStringLiteral("C:/missing/OVMF_VARS.fd");
        assets.openCoreDisk = QStringLiteral("C:/missing/OpenCore.raw");
        assets.systemDisk = QStringLiteral("C:/missing/macOS.qcow2");
        QString reason;
        QVERIFY(!assets.isValid(&reason));
        QVERIFY(reason.contains(QStringLiteral("OVMF code")));
    }

    void qemuBootAssetsRejectEmptyFiles()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto createFile = [&directory](const QString &name, const QByteArray &data) {
            const QString path = directory.filePath(name);
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly))
                return QString();
            if (!data.isEmpty())
                file.write(data);
            file.close();
            return path;
        };

        QemuBootAssets assets;
        assets.ovmfCode = createFile(QStringLiteral("OVMF_CODE.fd"), QByteArray());
        assets.ovmfVars = createFile(QStringLiteral("OVMF_VARS.fd"), QByteArray("vars"));
        assets.openCoreDisk = createFile(QStringLiteral("OpenCore.raw"), QByteArray("efi"));
        assets.systemDisk = createFile(QStringLiteral("system.qcow2"), QByteArray("qcow"));
        QVERIFY(!assets.ovmfCode.isEmpty());
        QString reason;
        QVERIFY(!assets.isValid(&reason));
        QVERIFY(reason.contains(QStringLiteral("empty or unreadable")));

        assets.ovmfCode = createFile(QStringLiteral("OVMF_CODE_valid.fd"), QByteArray("firmware"));
        assets.systemDisk = createFile(QStringLiteral("system-empty.qcow2"), QByteArray());
        QVERIFY(!assets.isValid(&reason));
        QVERIFY(reason.contains(QStringLiteral("system disk")));
        QVERIFY(reason.contains(QStringLiteral("empty or unreadable")));
    }

    void firmwareVariablesAreCopiedPerVmWithoutOverwriting()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString templatePath = directory.filePath(QStringLiteral("OVMF_VARS.template.fd"));
        const QString vmDirectory = directory.filePath(QStringLiteral("vm-one"));
        const QString destinationPath = vmDirectory + QStringLiteral("/OVMF_VARS.fd");

        QFile source(templatePath);
        QVERIFY(source.open(QIODevice::WriteOnly));
        const QByteArray contents("firmware-vars-template");
        QCOMPARE(source.write(contents), qint64(contents.size()));
        source.close();

        QString error;
        QVERIFY2(QemuAssetProvisioner::copyFirmwareVariablesTemplate(
                     templatePath, destinationPath, &error), qPrintable(error));
        QFile copy(destinationPath);
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), contents);
        copy.close();

        QVERIFY(!QemuAssetProvisioner::copyFirmwareVariablesTemplate(
            templatePath, destinationPath, &error));
        QVERIFY(error.contains(QStringLiteral("overwrite")));
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), contents);
    }

    void firmwareVariablesRejectMissingTemplate()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QString error;
        QVERIFY(!QemuAssetProvisioner::copyFirmwareVariablesTemplate(
            directory.filePath(QStringLiteral("missing.fd")),
            directory.filePath(QStringLiteral("vm/OVMF_VARS.fd")), &error));
        QVERIFY(!error.isEmpty());
    }

    void qcow2ProvisionerRejectsUnsafeSizeBeforeStartingProcess()
    {
        QemuAssetProvisioner provisioner;
        bool callbackCalled = false;
        bool success = true;
        QString message;
        provisioner.createSystemDiskAsync(
            QStringLiteral("qemu-img"),
            QStringLiteral("unused.qcow2"),
            8,
            [&](bool result, const QString &detail) {
                callbackCalled = true;
                success = result;
                message = detail;
            });
        QVERIFY(callbackCalled);
        QVERIFY(!success);
        QVERIFY(message.contains(QStringLiteral("16 and 4096")));
    }

    void qemuBackendReportsMissingExecutable()
    {
        QemuBackend backend(QStringLiteral("Z:/not-a-real-qemu.exe"));
        QString reason;
        QVERIFY(!backend.isAvailable(&reason));
        QVERIFY(!reason.isEmpty());
    }

    void defaultConfigurationIsValid()
    {
        std::fprintf(stderr, "[TEST-SLOT] defaultConfigurationIsValid\n");
        std::fflush(stderr);
        const VmConfig config;
        QString error;
        QVERIFY2(config.isValid(&error), qPrintable(error));
        QCOMPARE(config.schemaVersion, 1);
        QCOMPARE(config.name, QStringLiteral("macOS VM"));
        QCOMPARE(config.cpuCores, 6);
        QVERIFY(!config.id.isEmpty());
    }

    void rejectsInvalidValues()
    {
        std::fprintf(stderr, "[TEST-SLOT] rejectsInvalidValues\n");
        std::fflush(stderr);
        VmConfig config;
        QString error;
        config.name = QStringLiteral("   ");
        QVERIFY(!config.isValid(&error));
        QVERIFY(!error.isEmpty());

        config = VmConfig{};
        config.id.clear();
        QVERIFY(!config.isValid(&error));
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
        std::fprintf(stderr, "[TEST-SLOT] savesAndLoadsConfiguration\n");
        std::fflush(stderr);
        VmConfig expected;
        expected.name = QStringLiteral("Test macOS VM");
        expected.cpuCores = 6;
        expected.memoryMiB = 12288;
        expected.diskGiB = 128;
        expected.ovmfCodePath = QStringLiteral("C:/VM/OVMF_CODE.fd");
        expected.ovmfVarsPath = QStringLiteral("C:/VM/OVMF_VARS.fd");
        expected.openCoreDiskPath = QStringLiteral("C:/VM/OpenCore.raw");
        expected.systemDiskPath = QStringLiteral("C:/VM/macOS.qcow2");
        expected.installerIsoPath = QStringLiteral("C:/VM/Install macOS.iso");

        QString error;
        QVERIFY2(ConfigStore::save(expected, &error), qPrintable(error));
        VmConfig actual;
        QVERIFY2(ConfigStore::load(&actual, &error), qPrintable(error));
        QCOMPARE(actual.id, expected.id);
        QCOMPARE(actual.schemaVersion, expected.schemaVersion);
        QCOMPARE(actual.name, expected.name);
        QCOMPARE(actual.cpuCores, expected.cpuCores);
        QCOMPARE(actual.memoryMiB, expected.memoryMiB);
        QCOMPARE(actual.diskGiB, expected.diskGiB);
        QCOMPARE(actual.ovmfCodePath, expected.ovmfCodePath);
        QCOMPARE(actual.ovmfVarsPath, expected.ovmfVarsPath);
        QCOMPARE(actual.openCoreDiskPath, expected.openCoreDiskPath);
        QCOMPARE(actual.systemDiskPath, expected.systemDiskPath);
        QCOMPARE(actual.installerIsoPath, expected.installerIsoPath);
    }

    void savesAndLoadsMultipleVMs()
    {
        std::fprintf(stderr, "[TEST-SLOT] savesAndLoadsMultipleVMs\n");
        std::fflush(stderr);
        VmConfig first;
        first.name = QStringLiteral("Development VM");
        VmConfig second;
        second.name = QStringLiteral("Test VM");
        second.memoryMiB = 4096;

        QString error;
        QVERIFY2(ConfigStore::saveAll({first, second}, &error), qPrintable(error));

        QList<VmConfig> loaded;
        QVERIFY2(ConfigStore::loadAll(&loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(0).id, first.id);
        QCOMPARE(loaded.at(0).name, first.name);
        QCOMPARE(loaded.at(1).id, second.id);
        QCOMPARE(loaded.at(1).memoryMiB, 4096);
    }

    void rejectsDuplicateVmNames()
    {
        std::fprintf(stderr, "[TEST-SLOT] rejectsDuplicateVmNames\n");
        std::fflush(stderr);
        VmConfig first;
        first.name = QStringLiteral("Same Name");
        VmConfig second;
        second.name = QStringLiteral("same name");

        QString error;
        QVERIFY(!ConfigStore::saveAll({first, second}, &error));
        QVERIFY(!error.isEmpty());
    }

    void migratesLegacySingleVmFile()
    {
        std::fprintf(stderr, "[TEST-SLOT] migratesLegacySingleVmFile\n");
        std::fflush(stderr);
        const QString path = ConfigStore::filePath();
        const QFileInfo info(path);
        QVERIFY(QDir().mkpath(info.absolutePath()));

        QJsonObject legacy;
        legacy.insert(QStringLiteral("schemaVersion"), 1);
        legacy.insert(QStringLiteral("name"), QStringLiteral("Old VM"));
        legacy.insert(QStringLiteral("cpuCores"), 3);
        legacy.insert(QStringLiteral("memoryMiB"), 6144);
        legacy.insert(QStringLiteral("diskGiB"), 80);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(legacy).toJson());
        file.close();

        QList<VmConfig> loaded;
        QString error;
        QVERIFY2(ConfigStore::loadAll(&loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().name, QStringLiteral("Old VM"));
        QCOMPARE(loaded.first().cpuCores, 3);

        QFile migrated(path);
        QVERIFY(migrated.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(migrated.readAll()).object();
        QCOMPARE(root.value(QStringLiteral("schemaVersion")).toInt(), 2);
        QVERIFY(root.value(QStringLiteral("vms")).isArray());
    }

    void refusesToSaveInvalidConfiguration()
    {
        std::fprintf(stderr, "[TEST-SLOT] refusesToSaveInvalidConfiguration\n");
        std::fflush(stderr);
        VmConfig invalid;
        invalid.cpuCores = 0;
        QString error;
        QVERIFY(!ConfigStore::save(invalid, &error));
        QVERIFY(!error.isEmpty());

        invalid = VmConfig{};
        invalid.id.clear();
        QVERIFY(!ConfigStore::save(invalid, &error));
        QVERIFY(!error.isEmpty());
    }

    void rejectsMissingIdInCurrentCollection()
    {
        std::fprintf(stderr, "[TEST-SLOT] rejectsMissingIdInCurrentCollection\n");
        std::fflush(stderr);
        const QString path = ConfigStore::filePath();
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));

        QJsonObject vm;
        vm.insert(QStringLiteral("schemaVersion"), 1);
        vm.insert(QStringLiteral("name"), QStringLiteral("Missing ID"));
        vm.insert(QStringLiteral("cpuCores"), 2);
        vm.insert(QStringLiteral("memoryMiB"), 4096);
        vm.insert(QStringLiteral("diskGiB"), 64);
        QJsonObject root;
        root.insert(QStringLiteral("schemaVersion"), 2);
        root.insert(QStringLiteral("vms"), QJsonArray{vm});

        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(root).toJson());
        file.close();

        QList<VmConfig> loaded;
        QString error;
        QVERIFY(!ConfigStore::loadAll(&loaded, &error));
        QVERIFY(!error.isEmpty());
        file.remove();
    }

    void unavailableBackendNeverClaimsToStart()
    {
        std::fprintf(stderr, "[TEST-SLOT] unavailableBackendNeverClaimsToStart\n");
        std::fflush(stderr);
        UnavailableBackend backend;
        VmConfig config;
        QString reason;

        QVERIFY(!backend.isAvailable(&reason));
        QVERIFY(!reason.isEmpty());
        QCOMPARE(backend.state(config.id), VmRuntimeState::Unsupported);

        BackendResult startResult;
        backend.startAsync(config, [&](const BackendResult &result) { startResult = result; });
        QVERIFY(!startResult.success);
        QVERIFY(!startResult.message.isEmpty());
        QCOMPARE(backend.state(config.id), VmRuntimeState::Unsupported);

        BackendResult stopResult;
        backend.stopAsync(config.id, [&](const BackendResult &result) { stopResult = result; });
        QVERIFY(!stopResult.success);
        QVERIFY(!stopResult.message.isEmpty());
        QCOMPARE(backend.state(config.id), VmRuntimeState::Unsupported);
    }

    void rejectsMalformedConfigurationFile()
    {
        std::fprintf(stderr, "[TEST-SLOT] rejectsMalformedConfigurationFile\n");
        std::fflush(stderr);
        const QString path = ConfigStore::filePath();
        const QFileInfo info(path);
        QVERIFY(QDir().mkpath(info.absolutePath()));

        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("{ this is not valid JSON");
        file.close();

        QList<VmConfig> configs;
        QString error;
        QVERIFY(!ConfigStore::loadAll(&configs, &error));
        QVERIFY(!error.isEmpty());
        file.remove();
    }

    void lifecycleControllerReconcilesExitedBackendBeforeRestart()
    {
        FakeBackend backend;
        VmLifecycleController controller(&backend);
        VmConfig config;
        QString error;
        QVERIFY2(controller.start(config, &error), qPrintable(error));
        backend.completeStart(true);
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Running);

        backend.states.insert(config.id, VmRuntimeState::Stopped);
        QVERIFY2(controller.start(config, &error), qPrintable(error));
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Starting);
    }

    void lifecycleControllerCoordinatesAsyncStartAndStop()
    {
        std::fprintf(stderr, "[TEST-SLOT] lifecycleControllerCoordinatesAsyncStartAndStop\n");
        std::fflush(stderr);
        FakeBackend backend;
        VmLifecycleController controller(&backend);
        VmConfig config;
        config.name = QStringLiteral("Lifecycle test VM");
        config.memoryMiB = 4096;

        QString error;
        QVERIFY2(controller.start(config, &error), qPrintable(error));
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Starting);
        QCOMPARE(backend.lastConfig.memoryMiB, config.memoryMiB);
        QVERIFY(!controller.start(config, &error));

        backend.completeStart();
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Running);

        QVERIFY2(controller.stop(config.id, &error), qPrintable(error));
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Stopping);
        backend.completeStop();
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Stopped);
    }

    void lifecycleControllerRequiresBackendConfirmedRunningStateForStop()
    {
        FakeBackend backend;
        VmLifecycleController controller(&backend);
        VmConfig config;
        config.name = QStringLiteral("Unverified running VM");

        // Simulate a stale persisted Running state while the live backend says Stopped.
        QVERIFY2(controller.start(config), "Initial fake start should be accepted.");
        backend.completeStart(true);
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Running);

        // The backend now reports Stopped, but the controller's persisted state is Running.
        backend.states.insert(config.id, VmRuntimeState::Stopped);
        QString error;
        QVERIFY(!controller.stop(config.id, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Running);
    }

    void lifecycleControllerRequiresBackendConfirmedStoppedState()
    {
        FakeBackend backend;
        VmLifecycleController controller(&backend);
        VmConfig config;
        config.name = QStringLiteral("Unverified VM");
        backend.states.insert(config.id, VmRuntimeState::Unknown);

        QString error;
        QVERIFY(!controller.start(config, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Unknown);

        backend.states.insert(config.id, VmRuntimeState::Stopped);
        QVERIFY2(controller.start(config, &error), qPrintable(error));
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Starting);
    }

    void lifecycleControllerRecordsFailureAndIgnoresStaleCompletion()
    {
        FakeBackend backend;
        VmLifecycleController controller(&backend);
        VmConfig config;
        config.name = QStringLiteral("Failure and stale callback VM");

        QString error;
        QVERIFY2(controller.start(config, &error), qPrintable(error));
        backend.completeStart(false);
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Error);
        QCOMPARE(backend.states.value(config.id), VmRuntimeState::Stopped);

        // A retry is allowed only because the backend independently confirms Stopped.
        QVERIFY2(controller.start(config, &error), qPrintable(error));
        const auto staleCompletion = backend.lastStartCompletion;
        backend.completeStart(true);
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Running);

        QVERIFY2(controller.stop(config.id, &error), qPrintable(error));
        backend.completeStop(true);
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Stopped);

        QVERIFY2(controller.start(config, &error), qPrintable(error));
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Starting);

        // A duplicate callback from the previous operation must not finish this one.
        staleCompletion({false, QStringLiteral("Late stale failure")});
        QCoreApplication::processEvents();
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Starting);

        backend.completeStart(true);
        QTRY_COMPARE(controller.stateFor(config.id), VmRuntimeState::Running);
    }

    void lifecycleControllerReportsRuntimePersistenceFailure()
    {
        FakeBackend backend;
        VmLifecycleController controller(&backend);
        VmConfig config;
        config.name = QStringLiteral("Persistence failure VM");

        const QString runtimePath = RuntimeStateStore::filePath();
        QVERIFY(QDir().mkpath(runtimePath));

        QSignalSpy failureSpy(&controller, &VmLifecycleController::persistenceFailed);
        QString error;
        QVERIFY2(controller.start(config, &error), qPrintable(error));
        QCOMPARE(failureSpy.count(), 1);
        const QList<QVariant> arguments = failureSpy.takeFirst();
        QCOMPARE(arguments.at(0).toString(), config.id);
        QVERIFY(!arguments.at(1).toString().isEmpty());
        QCOMPARE(controller.stateFor(config.id), VmRuntimeState::Starting);

        QDir(runtimePath).removeRecursively();
    }

    void runtimeSnapshotRecoversActiveStatesAsUnknown()
    {
        std::fprintf(stderr, "[TEST-SLOT] runtimeSnapshotRecoversActiveStatesAsUnknown\n");
        std::fflush(stderr);
        VmRuntimeRecord running;
        running.vmId = QStringLiteral("vm-running");
        running.lastKnownState = VmRuntimeState::Running;
        running.lastTransitionUtc = QStringLiteral("2026-12-23T00:00:00Z");
        running.lastMessage = QStringLiteral("Guest process started");

        VmRuntimeRecord stopped;
        stopped.vmId = QStringLiteral("vm-stopped");
        stopped.lastKnownState = VmRuntimeState::Stopped;

        QString error;
        QVERIFY2(RuntimeStateStore::saveAll({running, stopped}, &error), qPrintable(error));

        QList<VmRuntimeRecord> loaded;
        QVERIFY2(RuntimeStateStore::loadAll(&loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(0).lastKnownState, VmRuntimeState::Unknown);
        QCOMPARE(loaded.at(0).lastMessage, running.lastMessage);
        QCOMPARE(loaded.at(1).lastKnownState, VmRuntimeState::Stopped);
    }

    void runtimeSnapshotBoundsLogAndRejectsDuplicateIds()
    {
        std::fprintf(stderr, "[TEST-SLOT] runtimeSnapshotBoundsLogAndRejectsDuplicateIds\n");
        std::fflush(stderr);
        VmRuntimeRecord record;
        record.vmId = QStringLiteral("vm-log");
        for (int i = 0; i < 205; ++i)
            record.recentLog.append(QString::number(i));

        QString error;
        QVERIFY2(RuntimeStateStore::saveAll({record}, &error), qPrintable(error));
        QList<VmRuntimeRecord> loaded;
        QVERIFY2(RuntimeStateStore::loadAll(&loaded, &error), qPrintable(error));
        QCOMPARE(loaded.first().recentLog.size(), 200);
        QCOMPARE(loaded.first().recentLog.first(), QStringLiteral("5"));
        QVERIFY(!RuntimeStateStore::saveAll({record, record}, &error));
        QVERIFY(!error.isEmpty());
    }
    void whpxFeatureStateParserRecognizesEnabledDisabledAndUnknown()
    {
        QCOMPARE(parseWHPXFeatureState(
                     QStringLiteral("Feature Name : HypervisorPlatform\nState : Enabled")),
                 WHPXFeatureState::Enabled);
        QCOMPARE(parseWHPXFeatureState(
                     QStringLiteral("Feature Name : HypervisorPlatform\nState : Disabled")),
                 WHPXFeatureState::Disabled);
        QCOMPARE(parseWHPXFeatureState(
                     QStringLiteral("Error: access denied")),
                 WHPXFeatureState::Unknown);
        QCOMPARE(parseWHPXFeatureState(
                     QStringLiteral("State : Enable Pending")),
                 WHPXFeatureState::Unknown);
        QCOMPARE(parseWHPXFeatureState(QString()), WHPXFeatureState::Unknown);
    }

    void whpxSelectionRequiresEveryHostCapability()
    {
        HostCapabilities host;
        host.isWindows = true;
        host.qemuAvailable = true;
        host.qemuWHPXSupported = true;
        host.virtualizationAvailableToWindows = true;
        host.whpxFeatureState = WHPXFeatureState::Enabled;
        QVERIFY(host.canUseWHPX());
        host.whpxFeatureState = WHPXFeatureState::Unknown;
        QVERIFY(host.canUseWHPX());
        host.whpxFeatureState = WHPXFeatureState::Disabled;
        QVERIFY(!host.canUseWHPX());
        host.whpxFeatureState = WHPXFeatureState::Enabled;

        host.virtualizationAvailableToWindows = false;
        QVERIFY(!host.canUseWHPX());
        // An active Windows hypervisor can own VMX, making the firmware
        // feature probe false even though virtualization is already active.
        host.windowsHypervisorPresent = true;
        QVERIFY(host.canUseWHPX());
        host.windowsHypervisorPresent = false;
        host.virtualizationAvailableToWindows = true;
        host.whpxFeatureState = WHPXFeatureState::Disabled;
        QVERIFY(!host.canUseWHPX());
        host.whpxFeatureState = WHPXFeatureState::Enabled;
        host.qemuWHPXSupported = false;
        QVERIFY(!host.canUseWHPX());
        host.qemuWHPXSupported = true;
        host.qemuAvailable = false;
        QVERIFY(!host.canUseWHPX());
        host.qemuAvailable = true;
        host.isWindows = false;
        QVERIFY(!host.canUseWHPX());
    }

    void kvmSelectionRequiresQemuSupportAndAccessibleDevice()
    {
        HostCapabilities host;
        host.isLinux = true;
        host.qemuAvailable = true;
        host.qemuKvmSupported = true;
        host.kvmDeviceAvailable = true;
        QVERIFY(host.canUseKVM());

        host.kvmDeviceAvailable = false;
        QVERIFY(!host.canUseKVM());
        host.kvmDeviceAvailable = true;
        host.qemuKvmSupported = false;
        QVERIFY(!host.canUseKVM());
        host.qemuKvmSupported = true;
        host.qemuAvailable = false;
        QVERIFY(!host.canUseKVM());
        host.qemuAvailable = true;
        host.isLinux = false;
        QVERIFY(!host.canUseKVM());
    }

    void hostCapabilitySummaryReportsKvmSignals()
    {
        HostCapabilities host;
        host.operatingSystem = QStringLiteral("Debian GNU/Linux");
        host.architecture = QStringLiteral("x86_64");
        host.isLinux = true;
        host.kvmDeviceAvailable = true;
        host.qemuAvailable = true;
        host.qemuVersion = QStringLiteral("QEMU emulator version 10.2.0");
        host.qemuKvmSupported = true;

        const QString summary = host.summary();
        QVERIFY(summary.contains(QStringLiteral("KVM device (/dev/kvm): accessible")));
        QVERIFY(summary.contains(QStringLiteral("KVM support in QEMU build: yes")));
        QVERIFY(!summary.contains(QStringLiteral("WHPX Windows optional feature")));
        QVERIFY(!summary.contains(QStringLiteral("Windows-visible CPU features")));
    }

    void hostCapabilitySummaryReportsIndependentWHPXSignals()
    {
        HostCapabilities host;
        host.operatingSystem = QStringLiteral("Windows 11");
        host.architecture = QStringLiteral("x86_64");
        host.isWindows = true;
        host.virtualizationAvailableToWindows = true;
        host.whpxFeatureState = WHPXFeatureState::Enabled;
        host.qemuAvailable = true;
        host.qemuVersion = QStringLiteral("QEMU emulator version 9.2.0");
        host.qemuExecutable = QStringLiteral("C:/QEMU/qemu-system-x86_64.exe");
        host.qemuWHPXSupported = false;

        const QString summary = host.summary();
        QVERIFY(summary.contains(QStringLiteral("CPU virtualization available to Windows: yes (firmware enabled or hypervisor active)")));
        QVERIFY(summary.contains(QStringLiteral("Windows hypervisor present: no")));
        QVERIFY(summary.contains(QStringLiteral("WHPX Windows optional feature: enabled")));
        QVERIFY(summary.contains(QStringLiteral("WHPX support in QEMU build: not detected")));
        QVERIFY(summary.contains(QStringLiteral("QEMU emulator version 9.2.0")));
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() == 3 && args.at(1) == QStringLiteral("--installer-test-fixture")) {
        std::fprintf(stdout, "fixture stdout\n");
        std::fprintf(stderr, "fixture stderr\n");
        std::fflush(stdout);
        std::fflush(stderr);
        return args.at(2).toInt();
    }
    VmConfigTests tests;
    const int result = QTest::qExec(&tests, argc, argv);
    std::fprintf(stderr, "[QTTEST-EXIT] %d\\n", result);
    std::fflush(stderr);
    return result;
}

#include "vm_config_tests.moc"
