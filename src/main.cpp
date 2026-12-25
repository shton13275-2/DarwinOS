#include "config_store.h"
#include "virtualization_backend.h"
#include "qemu_backend.h"
#include "vm_lifecycle_controller.h"
#include "host_capabilities.h"
#include "qemu_asset_provisioner.h"
#include "qemu_executable_finder.h"

#include <QApplication>
#include <QDialog>
#include <QDesktopServices>
#include <QProcess>
#include "qemu_installation.h"
#include <memory>
#include <QUrl>
#include <QFutureWatcher>
#include <QFormLayout>
#include <QFont>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QPointer>
#include <QStandardPaths>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QCloseEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSaveFile>
#include <QSettings>
#include "setup_draft.h"
#include <QSpinBox>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <QtConcurrent/QtConcurrentRun>

namespace
{
class SetupMainWindow final : public QMainWindow
{
public:
    QemuInstallation::State installationState;
protected:
    void closeEvent(QCloseEvent *event) override
    {
        if (installationState.running()) {
            event->ignore();
            QMessageBox::information(this, QStringLiteral("Installation in progress"),
                QStringLiteral("Wait for QEMU installation to finish before closing DarwinOS."));
            return;
        }
        QMainWindow::closeEvent(event);
    }
};

class VmSettingsDialog final : public QDialog
{
public:
    explicit VmSettingsDialog(const VmConfig &config, QWidget *parent = nullptr,
                              bool suggestPreparedAssets = false)
        : QDialog(parent), originalId(config.id)
    {
        setWindowTitle(QStringLiteral("VM Settings"));
        setMinimumWidth(640);

        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout();

        nameEdit = new QLineEdit(config.name, this);
        cpuSpin = new QSpinBox(this);
        cpuSpin->setRange(1, 64);
        cpuSpin->setSuffix(QStringLiteral(" cores"));
        cpuSpin->setValue(config.cpuCores);

        memorySpin = new QSpinBox(this);
        memorySpin->setRange(1024, 262144);
        memorySpin->setSingleStep(1024);
        memorySpin->setSuffix(QStringLiteral(" MiB"));
        memorySpin->setValue(config.memoryMiB);

        diskSpin = new QSpinBox(this);
        diskSpin->setRange(16, 4096);
        diskSpin->setSingleStep(16);
        diskSpin->setSuffix(QStringLiteral(" GiB"));
        diskSpin->setValue(config.diskGiB);

        form->addRow(QStringLiteral("VM name"), nameEdit);
        form->addRow(QStringLiteral("CPU"), cpuSpin);
        form->addRow(QStringLiteral("Memory"), memorySpin);
        form->addRow(QStringLiteral("Virtual disk"), diskSpin);

        const auto addFilePicker = [this, form](const QString &label,
                                                const QString &initialPath,
                                                const QString &filter,
                                                QLineEdit **target) {
            auto *container = new QWidget(this);
            auto *row = new QHBoxLayout(container);
            row->setContentsMargins(0, 0, 0, 0);
            auto *pathEdit = new QLineEdit(initialPath, container);
            auto *browseButton = new QPushButton(QStringLiteral("Browse..."), container);
            row->addWidget(pathEdit, 1);
            row->addWidget(browseButton);
            connect(browseButton, &QPushButton::clicked, this,
                    [this, label, filter, pathEdit] {
                const QString selected = QFileDialog::getOpenFileName(
                    this, label, pathEdit->text(), filter);
                if (!selected.isEmpty())
                    pathEdit->setText(selected);
            });
            form->addRow(label, container);
            *target = pathEdit;
        };

        addFilePicker(QStringLiteral("OVMF code firmware"), config.ovmfCodePath,
                      QStringLiteral("Firmware images (*.fd *.bin);;All files (*)"),
                      &ovmfCodeEdit);
        addFilePicker(QStringLiteral("Per-VM OVMF variables"), config.ovmfVarsPath,
                      QStringLiteral("Firmware variables (*.fd *.bin);;All files (*)"),
                      &ovmfVarsEdit);
        addFilePicker(QStringLiteral("OpenCore + Recovery disk (raw/VHDX)"), config.openCoreDiskPath,
                      QStringLiteral("EFI disk images (*.raw *.img *.vhdx);;All files (*)"),
                      &openCoreDiskEdit);
        addFilePicker(QStringLiteral("macOS system disk (qcow2)"), config.systemDiskPath,
                      QStringLiteral("QCOW2 images (*.qcow2);;All files (*)"),
                      &systemDiskEdit);
        addFilePicker(QStringLiteral("macOS installer ISO (optional)"), config.installerIsoPath,
                      QStringLiteral("ISO images (*.iso);;All files (*)"),
                      &installerIsoEdit);

        auto *importButton = new QPushButton(QStringLiteral("Import prepared assets..."), this);
        layout->addWidget(importButton);
        connect(importButton, &QPushButton::clicked, this, [this] {
            QString path;
#ifdef Q_OS_WIN
            const QString localRoot = qEnvironmentVariable("LOCALAPPDATA");
            if (!localRoot.isEmpty()) {
                const QString candidate = QDir(localRoot).filePath(
                    QStringLiteral("DarwinOS/Assets/macOS26/darwinos-assets.json"));
                if (QFileInfo(candidate).isFile() && QFileInfo(candidate).isReadable() &&
                    QMessageBox::question(this, QStringLiteral("Prepared assets found"),
                        QStringLiteral("Use the manifest found in the default setup directory?\\n%1").arg(candidate),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes)
                    path = candidate;
            }
#endif
            if (path.isEmpty())
                path = QFileDialog::getOpenFileName(
                    this, QStringLiteral("Select asset manifest"), QString(),
                    QStringLiteral("Asset manifests (*.json);;All files (*)"));
            if (path.isEmpty())
                return;
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) {
                QMessageBox::warning(this, QStringLiteral("Import failed"),
                                     QStringLiteral("Cannot read manifest or file exceeds 1 MiB."));
                return;
            }
            QByteArray data = file.readAll();
            if (data.startsWith(QByteArray::fromHex("efbbbf")))
                data.remove(0, 3);
            QJsonParseError error;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
            const QJsonObject obj = doc.object();
            if (error.error != QJsonParseError::NoError || !doc.isObject() ||
                obj.value(QStringLiteral("schemaVersion")).toInt(-1) != 1) {
                QMessageBox::warning(this, QStringLiteral("Import failed"),
                                     QStringLiteral("Invalid or unsupported asset manifest."));
                return;
            }
            const QString keys[] = {QStringLiteral("ovmfCode"), QStringLiteral("ovmfVars"),
                                    QStringLiteral("openCoreDisk"), QStringLiteral("systemDisk")};
            QLineEdit *edits[] = {ovmfCodeEdit, ovmfVarsEdit, openCoreDiskEdit, systemDiskEdit};
            QStringList paths;
            for (int i = 0; i < 4; ++i) {
                const QString value = obj.value(keys[i]).toString().trimmed();
                if (value.isEmpty() || !QDir::isAbsolutePath(value) ||
                    !QFileInfo(value).isFile() || !QFileInfo(value).isReadable() ||
                    QFileInfo(value).size() <= 0 ||
                    ((i == 1 || i == 3) && !QFileInfo(value).isWritable())) {
                    QMessageBox::warning(this, QStringLiteral("Import failed"),
                        QStringLiteral("Missing or inaccessible asset: %1").arg(keys[i]));
                    return;
                }
                paths.append(value);
            }
            if (QMessageBox::question(this, QStringLiteral("Import prepared assets"),
                QStringLiteral("Replace the four boot file paths in this dialog? "
                               "Use writable storage dedicated to this VM only. No files will be copied or modified."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
            for (int i = 0; i < 4; ++i)
                edits[i]->setText(paths.at(i));
        });

        auto *prepareButton = new QPushButton(QStringLiteral("Prepare storage"), this);
        auto *prepareHint = new QLabel(
            QStringLiteral("Creates a private OVMF variables file and a sparse qcow2 disk for this VM."),
            this);
        prepareHint->setWordWrap(true);
        layout->addWidget(prepareHint);
        layout->addWidget(prepareButton);
        connect(prepareButton, &QPushButton::clicked, this, [this, prepareButton] {
            const QString templatePath = QFileDialog::getOpenFileName(
                this, QStringLiteral("Select OVMF_VARS template"),
                ovmfVarsEdit->text(),
                QStringLiteral("Firmware variables (*.fd *.bin);;All files (*)"));
            if (templatePath.isEmpty())
                return;

            QString qemuImg;
            const QString qemu = findQemuExecutable();
            if (!qemu.isEmpty()) {
#ifdef Q_OS_WIN
                const QString toolName = QStringLiteral("qemu-img.exe");
#else
                const QString toolName = QStringLiteral("qemu-img");
#endif
                const QFileInfo sibling(QFileInfo(qemu).dir().filePath(toolName));
                if (sibling.isFile() && sibling.isExecutable())
                    qemuImg = sibling.absoluteFilePath();
            }
            if (qemuImg.isEmpty())
                qemuImg = QStandardPaths::findExecutable(QStringLiteral("qemu-img"));
            if (qemuImg.isEmpty()) {
                qemuImg = QFileDialog::getOpenFileName(
                    this, QStringLiteral("Select qemu-img executable"),
                    QString(),
#ifdef Q_OS_WIN
                    QStringLiteral("qemu-img.exe (qemu-img.exe);;All files (*)")
#else
                    QStringLiteral("qemu-img (qemu-img);;All files (*)")
#endif
                );
            }
            if (qemuImg.isEmpty())
                return;

            const QString vmDirectory = QDir(
                QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                .filePath(QStringLiteral("vms/%1").arg(originalId));
            const QString varsPath = QDir(vmDirectory).filePath(QStringLiteral("OVMF_VARS.fd"));
            const QString diskPath = QDir(vmDirectory).filePath(QStringLiteral("system.qcow2"));

            QString error;
            if (!QemuAssetProvisioner::copyFirmwareVariablesTemplate(
                    templatePath, varsPath, &error)) {
                QMessageBox::warning(this, QStringLiteral("Storage preparation failed"), error);
                return;
            }
            ovmfVarsEdit->setText(varsPath);

            prepareButton->setEnabled(false);
            prepareButton->setText(QStringLiteral("Creating virtual disk..."));
            auto *provisioner = new QemuAssetProvisioner(this);
            const QPointer<VmSettingsDialog> guardedThis(this);
            provisioner->createSystemDiskAsync(
                qemuImg, diskPath, diskSpin->value(),
                [guardedThis, provisioner, prepareButton, diskPath, varsPath](bool success,
                                                                     const QString &message) {
                    provisioner->deleteLater();
                    if (!guardedThis)
                        return;
                    prepareButton->setEnabled(true);
                    prepareButton->setText(QStringLiteral("Prepare storage"));
                    if (!success) {
                        QFile::remove(varsPath);
                        guardedThis->ovmfVarsEdit->clear();
                        QMessageBox::warning(guardedThis,
                                             QStringLiteral("Storage preparation failed"),
                                             message);
                        return;
                    }
                    guardedThis->systemDiskEdit->setText(diskPath);
                    QMessageBox::information(guardedThis,
                                             QStringLiteral("Storage prepared"),
                                             message);
                });
        });

        layout->addLayout(form);

        auto *checkButton = new QPushButton(QStringLiteral("Check boot files"), this);
        layout->addWidget(checkButton);
        connect(checkButton, &QPushButton::clicked, this, [this] {
            QStringList issues;
            const auto checkFile = [&issues](const QString &label, const QString &path,
                                             bool writable, bool optional = false) {
                if (path.isEmpty()) {
                    if (!optional)
                        issues.append(label + QStringLiteral(": not selected"));
                    return;
                }
                const QFileInfo info(path);
                if (!info.isFile() || !info.isReadable())
                    issues.append(label + QStringLiteral(": missing or unreadable file"));
                else if (info.size() <= 0)
                    issues.append(label + QStringLiteral(": file is empty"));
                else if (writable && !info.isWritable())
                    issues.append(label + QStringLiteral(": file is not writable"));
            };
            const VmConfig current = this->config();
            checkFile(QStringLiteral("OVMF code"), current.ovmfCodePath, false);
            checkFile(QStringLiteral("OVMF variables"), current.ovmfVarsPath, true);
            checkFile(QStringLiteral("OpenCore / Recovery"), current.openCoreDiskPath, false);
            checkFile(QStringLiteral("System disk"), current.systemDiskPath, true);
            checkFile(QStringLiteral("Installer ISO"), current.installerIsoPath, false, true);
            if (issues.isEmpty())
                QMessageBox::information(this, QStringLiteral("Boot file check"),
                    QStringLiteral("All selected boot files passed basic file-access checks. "
                                   "Image contents and guest boot compatibility are not verified."));
            else
                QMessageBox::warning(this, QStringLiteral("Boot file check"),
                    issues.join(QStringLiteral("\n")));
        });

        auto *saveButton = new QPushButton(QStringLiteral("Save"), this);
        auto *cancelButton = new QPushButton(QStringLiteral("Cancel"), this);
        auto *buttons = new QHBoxLayout();
        buttons->addStretch();
        buttons->addWidget(cancelButton);
        buttons->addWidget(saveButton);
        layout->addLayout(buttons);

        connect(saveButton, &QPushButton::clicked, this, [this] { accept(); });
        connect(cancelButton, &QPushButton::clicked, this, [this] { reject(); });
#ifdef Q_OS_WIN
        if (suggestPreparedAssets && config.ovmfCodePath.isEmpty() &&
            config.ovmfVarsPath.isEmpty() && config.openCoreDiskPath.isEmpty() &&
            config.systemDiskPath.isEmpty()) {
            const QString root = qEnvironmentVariable("LOCALAPPDATA");
            if (!root.isEmpty()) {
                const QFileInfo manifest(QDir(root).filePath(
                    QStringLiteral("DarwinOS/Assets/macOS26/darwinos-assets.json")));
                if (manifest.isFile() && manifest.isReadable())
                    QTimer::singleShot(0, importButton, [importButton] { importButton->click(); });
            }
        }
#else
        Q_UNUSED(suggestPreparedAssets);
#endif
    }

    VmConfig config() const
    {
        VmConfig result;
        result.id = originalId;
        result.name = nameEdit->text().trimmed();
        result.cpuCores = cpuSpin->value();
        result.memoryMiB = memorySpin->value();
        result.diskGiB = diskSpin->value();
        result.ovmfCodePath = ovmfCodeEdit->text().trimmed();
        result.ovmfVarsPath = ovmfVarsEdit->text().trimmed();
        result.openCoreDiskPath = openCoreDiskEdit->text().trimmed();
        result.systemDiskPath = systemDiskEdit->text().trimmed();
        result.installerIsoPath = installerIsoEdit->text().trimmed();
        return result;
    }

private:
    QString originalId;
    QLineEdit *nameEdit = nullptr;
    QSpinBox *cpuSpin = nullptr;
    QSpinBox *memorySpin = nullptr;
    QSpinBox *diskSpin = nullptr;
    QLineEdit *ovmfCodeEdit = nullptr;
    QLineEdit *ovmfVarsEdit = nullptr;
    QLineEdit *openCoreDiskEdit = nullptr;
    QLineEdit *systemDiskEdit = nullptr;
    QLineEdit *installerIsoEdit = nullptr;
};

QString configSummary(const VmConfig &config)
{
    return QStringLiteral("%1\n%2 CPU cores  •  %3 MiB RAM  •  %4 GiB disk")
        .arg(config.name)
        .arg(config.cpuCores)
        .arg(config.memoryMiB)
        .arg(config.diskGiB)
        + (config.ovmfCodePath.isEmpty() || config.ovmfVarsPath.isEmpty()
           || config.openCoreDiskPath.isEmpty() || config.systemDiskPath.isEmpty()
               ? QStringLiteral("\nUEFI boot assets: not configured")
               : QStringLiteral("\nUEFI boot assets: configured"))
        + (config.installerIsoPath.isEmpty()
               ? QStringLiteral("\nInstaller ISO: not selected")
               : QStringLiteral("\nInstaller ISO: selected"));
}
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("DarwinOS Lite"));
    QApplication::setOrganizationName(QStringLiteral("DarwinOS"));

    SetupMainWindow window;
    window.setWindowTitle(QStringLiteral("DarwinOS Lite"));
    window.resize(760, 560);

    auto *central = new QWidget(&window);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(32, 28, 32, 28);
    layout->setSpacing(14);

    auto *title = new QLabel(QStringLiteral("DarwinOS Lite"), central);
    QFont titleFont = title->font();
    titleFont.setPointSize(24);
    titleFont.setBold(true);
    title->setFont(titleFont);

    auto *subtitle = new QLabel(
        QStringLiteral("Manage virtual machine configurations"), central);
    auto *hostStatus = new QLabel(QStringLiteral("Checking host capabilities..."), central);
    hostStatus->setWordWrap(true);
    auto *vmList = new QListWidget(central);
    vmList->setMinimumHeight(180);
    auto *status = new QLabel(central);
    status->setObjectName(QStringLiteral("statusLabel"));
    status->setWordWrap(true);

    auto *exportHostButton = new QPushButton(QStringLiteral("Save host diagnostics..."), central);
    exportHostButton->setEnabled(false);
    auto *addButton = new QPushButton(QStringLiteral("New VM"), central);
    auto *editButton = new QPushButton(QStringLiteral("Edit"), central);
    auto *deleteButton = new QPushButton(QStringLiteral("Delete"), central);
    auto *startButton = new QPushButton(QStringLiteral("START"), central);
    auto *stopButton = new QPushButton(QStringLiteral("STOP"), central);
    startButton->setMinimumHeight(44);
    stopButton->setMinimumHeight(44);

    auto *manageButtons = new QHBoxLayout();
    auto *recheckButton = new QPushButton(QStringLiteral("Recheck host capabilities"), central);
    recheckButton->setEnabled(false);
    auto *installationState = &window.installationState;
    auto *setupButton = new QPushButton(QStringLiteral("Setup assistant"), central);
    manageButtons->addWidget(setupButton);
    QObject::connect(setupButton, &QPushButton::clicked, &window, [&window, addButton, hostStatus, exportHostButton, setupButton, recheckButton, installationState] {
        if (installationState->running()) return;
        if (!exportHostButton->isEnabled()) {
            QMessageBox::information(&window, QStringLiteral("Setup assistant"),
                                     QStringLiteral("Host diagnostics are still running. Please try again when they finish."));
            return;
        }
#ifdef Q_OS_WIN
        if (findQemuExecutable().isEmpty()) {
            const QString winget = QStandardPaths::findExecutable(QStringLiteral("winget.exe"));
            if (!winget.isEmpty() && QMessageBox::question(&window, QStringLiteral("Install QEMU"),
                QStringLiteral("Start QEMU installation using Windows Package Manager? "
                               "Review any installer and Windows permission prompts. "
                               "After successful installation, host diagnostics will refresh automatically."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                if (!installationState->begin()) return;
                auto *installer = new QProcess(&window);
                setupButton->setEnabled(false);
                recheckButton->setEnabled(false);
                setupButton->setText(QStringLiteral("Installing QEMU..."));
                installer->setProcessChannelMode(QProcess::MergedChannels);
                const auto output = std::make_shared<QByteArray>();
                const auto drainOutput = [installer, output] {
                    QemuInstallation::appendOutput(*output, installer->readAll());
                };
                QObject::connect(installer, &QProcess::readyRead, installer, drainOutput);
                QObject::connect(installer, &QProcess::errorOccurred, &window,
                    [installer, setupButton, recheckButton, installationState, &window](QProcess::ProcessError error) {
                        if (error != QProcess::FailedToStart || !installationState->finish())
                            return;
                        setupButton->setText(QStringLiteral("Setup assistant"));
                        setupButton->setEnabled(true);
                        recheckButton->setEnabled(true);
                        QMessageBox::warning(&window, QStringLiteral("Installation could not start"),
                            QStringLiteral("%1\nOpen Setup assistant again to retry or use manual download.").arg(installer->errorString()));
                        installer->deleteLater();
                    });
                QObject::connect(installer, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                    &window, [installer, setupButton, recheckButton, installationState, output, drainOutput, &window](int code, QProcess::ExitStatus status) {
                        drainOutput();
                        if (!installationState->finish()) return;
                        setupButton->setEnabled(true);
                        recheckButton->setEnabled(true);
                        installer->deleteLater();
                        if (QemuInstallation::succeeded(code, status)) {
                            recheckButton->setProperty("resumeSetupAfterInstall", true);
                            if (recheckButton->isEnabled())
                                recheckButton->click();
                        } else {
                            QMessageBox failure(QMessageBox::Warning, QStringLiteral("Installation not completed"),
                                QStringLiteral("Windows Package Manager exited with code %1. Retry or use manual download.").arg(code),
                                QMessageBox::Ok, &window);
                            failure.setTextFormat(Qt::PlainText);
                            failure.setDetailedText(QString::fromUtf8(*output));
                            failure.exec();
                        }
                    });
                installer->start(winget, QemuInstallation::arguments());
                return;
            }
            const auto choice = QMessageBox::question(&window, QStringLiteral("QEMU not found"),
                QStringLiteral("QEMU is required to start virtual machines. Open the official QEMU download page? "
                               "After installation, use Recheck host capabilities. Choose No to configure a VM without QEMU."),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes);
            if (choice == QMessageBox::Cancel)
                return;
            if (choice == QMessageBox::Yes) {
                if (!QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.qemu.org/download/"))))
                    QMessageBox::warning(&window, QStringLiteral("Cannot open browser"),
                                         QStringLiteral("Visit https://www.qemu.org/download/ manually."));
                return;
            }
        }
#endif
        QMessageBox prompt(&window);
        prompt.setWindowTitle(QStringLiteral("Setup assistant"));
        prompt.setTextFormat(Qt::PlainText);
        prompt.setText(QStringLiteral("Review host diagnostics before creating a VM."));
        prompt.setDetailedText(hostStatus->text());
        prompt.setInformativeText(QStringLiteral("Next, select your boot files and use Prepare storage to create private VM storage. Existing files are not overwritten."));
        prompt.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
        if (prompt.exec() == QMessageBox::Ok)
            addButton->click();
    });
    manageButtons->addWidget(addButton);
    manageButtons->addWidget(editButton);
    manageButtons->addWidget(deleteButton);
    manageButtons->addStretch();

    layout->addWidget(title);
    layout->addWidget(subtitle);
    layout->addWidget(hostStatus);

    QemuBackend backend;
    layout->addWidget(recheckButton);
    QObject::connect(recheckButton, &QPushButton::clicked, &window,
                     [&window, recheckButton, hostStatus, exportHostButton, setupButton, &backend] {
        recheckButton->setEnabled(false);
        exportHostButton->setEnabled(false);
        hostStatus->setText(QStringLiteral("Checking host capabilities..."));
        auto *watcher = new QFutureWatcher<HostCapabilities>(&window);
        QObject::connect(watcher, &QFutureWatcher<HostCapabilities>::finished, &window,
                         [watcher, recheckButton, hostStatus, exportHostButton, setupButton, &window, &backend] {
            const auto capabilities = watcher->result();
            hostStatus->setText(capabilities.summary());
            exportHostButton->setEnabled(true);
            recheckButton->setEnabled(true);
            watcher->deleteLater();
            const bool refreshed = backend.refreshExecutable(
                capabilities.qemuAvailable ? capabilities.qemuExecutable : QString());
            if (refreshed) {
                backend.setAccelerator(capabilities.canUseWHPX() ? QStringLiteral("whpx")
                    : (capabilities.canUseKVM() ? QStringLiteral("kvm") : QStringLiteral("tcg")));
            }
            const bool resumeSetup = recheckButton->property("resumeSetupAfterInstall").toBool();
            recheckButton->setProperty("resumeSetupAfterInstall", false);
            if (resumeSetup && refreshed && capabilities.qemuAvailable) {
                if (QMessageBox::question(&window, QStringLiteral("QEMU ready"),
                    QStringLiteral("QEMU was detected and the runtime backend was updated. Continue VM setup?"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes)
                    QTimer::singleShot(0, setupButton, [setupButton] { setupButton->click(); });
                return;
            }
            QMessageBox::information(&window, QStringLiteral("Host diagnostics"),
                !refreshed ? QStringLiteral("Diagnostics refreshed. Stop all VM sessions and recheck to update the runtime backend.")
                : capabilities.qemuAvailable ? QStringLiteral("Diagnostics and runtime backend refreshed.")
                : QStringLiteral("Diagnostics refreshed. QEMU is not available."));
        });
        watcher->setFuture(QtConcurrent::run(&HostCapabilities::detect));
    });
    layout->addWidget(exportHostButton);
    QObject::connect(exportHostButton, &QPushButton::clicked, &window, [&window, hostStatus] {
        const QString path = QFileDialog::getSaveFileName(
            &window, QStringLiteral("Save host diagnostics"),
            QStringLiteral("darwinos-host-diagnostics.txt"),
            QStringLiteral("Text files (*.txt);;All files (*)"));
        if (path.isEmpty())
            return;
        QSaveFile file(path);
        const QByteArray data = hostStatus->text().toUtf8() + '\n';
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
            QMessageBox::warning(&window, QStringLiteral("Export failed"), file.errorString());
            return;
        }
        QMessageBox::information(&window, QStringLiteral("Diagnostics saved"),
                                 QStringLiteral("Review the report before sharing it; it may contain local paths."));
    });
    layout->addWidget(vmList, 1);
    layout->addLayout(manageButtons);
    layout->addWidget(status);
    auto *runtimeButtons = new QHBoxLayout();
    runtimeButtons->addWidget(startButton);
    runtimeButtons->addWidget(stopButton);
    layout->addLayout(runtimeButtons);

    VmLifecycleController lifecycle(&backend, &window);

    QList<VmConfig> configs;
    QString loadError;
    const bool loaded = ConfigStore::loadAll(&configs, &loadError);
    const bool missingConfig = loadError.startsWith(QStringLiteral("No VM configuration"));
    const bool offerFirstSetup = configs.isEmpty() && (loaded || missingConfig) &&
        !QSettings().value(QStringLiteral("setup/skipAutomaticPrompt"), false).toBool();
    if (!loaded && !missingConfig) {
        QMessageBox::warning(&window, QStringLiteral("Configuration warning"), loadError);
    }

    const auto selectedIndex = [&]() -> int {
        const auto *item = vmList->currentItem();
        if (!item)
            return -1;
        const QString id = item->data(Qt::UserRole).toString();
        for (int i = 0; i < configs.size(); ++i) {
            if (configs.at(i).id == id)
                return i;
        }
        return -1;
    };

    const auto updateSelection = [&] {
        const int index = selectedIndex();
        const bool hasSelection = index >= 0;
        editButton->setEnabled(hasSelection);
        deleteButton->setEnabled(hasSelection);
        if (hasSelection) {
            const QString id = configs.at(index).id;
            const VmRuntimeState state = lifecycle.stateFor(id);
            startButton->setEnabled(state != VmRuntimeState::Running &&
                                    state != VmRuntimeState::Starting &&
                                    state != VmRuntimeState::Stopping);
            stopButton->setEnabled(state == VmRuntimeState::Running);
            status->setText(QStringLiteral("Configuration saved\n") +
                            configSummary(configs.at(index)) +
                            QStringLiteral("\nRuntime: ") +
                            RuntimeStateStore::stateToString(state) +
                            QStringLiteral("\n") + lifecycle.messageFor(id) +
                            QStringLiteral("\nBackend: ") + backend.displayName());
        } else {
            startButton->setEnabled(false);
            stopButton->setEnabled(false);
            status->setText(QStringLiteral("No virtual machines configured."));
        }
    };

    const auto refresh = [&] {
        const QString selectedId = vmList->currentItem()
            ? vmList->currentItem()->data(Qt::UserRole).toString() : QString();
        const QSignalBlocker blocker(vmList);
        vmList->clear();
        int restoreRow = -1;
        for (int i = 0; i < configs.size(); ++i) {
            auto *item = new QListWidgetItem(configs.at(i).name, vmList);
            item->setData(Qt::UserRole, configs.at(i).id);
            if (configs.at(i).id == selectedId)
                restoreRow = i;
        }
        if (!configs.isEmpty())
            vmList->setCurrentRow(restoreRow >= 0 ? restoreRow : 0);
        updateSelection();
    };

    const auto persist = [&]() -> bool {
        QString error;
        if (!ConfigStore::saveAll(configs, &error)) {
            QMessageBox::critical(&window, QStringLiteral("Save failed"), error);
            return false;
        }
        return true;
    };

    QObject::connect(vmList, &QListWidget::currentRowChanged, &window,
                     [&](int) { updateSelection(); });

    QObject::connect(addButton, &QPushButton::clicked, &window, [&] {
        VmConfig fresh;
        fresh.name = QStringLiteral("New VM");
        const bool firstSetup = configs.isEmpty();
        QSettings draft;
        if (firstSetup && SetupDraft::exists(draft)) {
            QMessageBox resume(&window);
            resume.setWindowTitle(QStringLiteral("Resume setup"));
            resume.setText(QStringLiteral("A saved VM setup draft is available."));
            auto *restore = resume.addButton(QStringLiteral("Restore draft"), QMessageBox::AcceptRole);
            auto *discard = resume.addButton(QStringLiteral("Discard draft"), QMessageBox::DestructiveRole);
            auto *cancel = resume.addButton(QMessageBox::Cancel);
            resume.setDefaultButton(restore);
            resume.setEscapeButton(cancel);
            resume.exec();
            if (resume.clickedButton() == discard) {
                if (QMessageBox::question(&window, QStringLiteral("Discard setup draft"),
                    QStringLiteral("Delete the saved settings? Existing disk and boot files will not be deleted."),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                    return;
                if (!SetupDraft::clear(draft)) {
                    QMessageBox::warning(&window, QStringLiteral("Setup draft"), QStringLiteral("Could not delete the setup draft."));
                    return;
                }
            } else if (resume.clickedButton() != restore) {
                return;
            }
            if (resume.clickedButton() == restore) {
                if (!SetupDraft::restore(draft, fresh)) {
                    QMessageBox::warning(&window, QStringLiteral("Setup draft"), QStringLiteral("Invalid saved draft. Discard it to start again."));
                    return;
                }
            }
        }
        VmSettingsDialog dialog(fresh, &window, firstSetup);
        if (dialog.exec() != QDialog::Accepted) {
            if (firstSetup && QMessageBox::question(&window, QStringLiteral("Save setup draft"),
                QStringLiteral("Save the current VM settings for the next setup attempt?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes) {
                const VmConfig pending = dialog.config();
                if (!SetupDraft::save(draft, pending))
                    QMessageBox::warning(&window, QStringLiteral("Setup draft"), QStringLiteral("Could not save the setup draft."));
            }
            return;
        }
        const VmConfig candidate = dialog.config();
        QString error;
        if (!candidate.isValid(&error)) {
            QMessageBox::warning(&window, QStringLiteral("Invalid settings"), error);
            return;
        }
        const bool firstVm = configs.isEmpty();
        configs.append(candidate);
        if (persist()) {
            refresh();
            if (firstVm) {
                if (!SetupDraft::clear(draft))
                    QMessageBox::warning(&window, QStringLiteral("Setup draft"), QStringLiteral("VM saved, but the setup draft could not be deleted."));
                const QemuBootAssets assets{candidate.ovmfCodePath, candidate.ovmfVarsPath,
                    candidate.openCoreDiskPath, candidate.systemDiskPath, candidate.installerIsoPath};
                QString assetReason;
                const bool assetsReady = assets.isConfigured() && assets.isValid(&assetReason);
                if (!assets.isConfigured())
                    assetReason = QStringLiteral("Boot files have not been configured.");
                QString backendReason;
                const bool backendReady = backend.isAvailable(&backendReason);
                QMessageBox report(&window);
                report.setWindowTitle(QStringLiteral("Setup summary"));
                report.setTextFormat(Qt::PlainText);
                report.setIcon(assetsReady && backendReady ? QMessageBox::Information : QMessageBox::Warning);
                report.setText(QStringLiteral("VM configuration saved: %1").arg(candidate.name));
                report.setInformativeText(
                    QStringLiteral("QEMU: %1\\nBoot files: %2\\n\\nGuest startup has not been tested.")
                        .arg(backendReady ? QStringLiteral("Available") : backendReason,
                             assetsReady ? QStringLiteral("Validation passed") : assetReason));
                report.setStandardButtons(QMessageBox::Ok);
                report.exec();
            }
        } else {
            configs.removeLast();
        }
    });

    QObject::connect(editButton, &QPushButton::clicked, &window, [&] {
        const int index = selectedIndex();
        if (index < 0)
            return;
        VmSettingsDialog dialog(configs.at(index), &window);
        if (dialog.exec() != QDialog::Accepted)
            return;
        const VmConfig previous = configs.at(index);
        configs[index] = dialog.config();
        if (!configs.at(index).isValid()) {
            configs[index] = previous;
            QMessageBox::warning(&window, QStringLiteral("Invalid settings"),
                                 QStringLiteral("Please check the VM settings."));
            return;
        }
        if (persist())
            refresh();
        else
            configs[index] = previous;
    });

    QObject::connect(deleteButton, &QPushButton::clicked, &window, [&] {
        const int index = selectedIndex();
        if (index < 0)
            return;
        const QString name = configs.at(index).name;
        if (QMessageBox::question(
                &window, QStringLiteral("Delete VM"),
                QStringLiteral("Delete the configuration for '%1'?").arg(name)) !=
            QMessageBox::Yes)
            return;
        const VmConfig removed = configs.takeAt(index);
        if (persist())
            refresh();
        else {
            configs.insert(index, removed);
            refresh();
        }
    });

    QObject::connect(&lifecycle, &VmLifecycleController::runtimeChanged, &window,
                     [&](const QString &vmId, VmRuntimeState, const QString &) {
        const int index = selectedIndex();
        if (index >= 0 && configs.at(index).id == vmId)
            updateSelection();
    });

    QObject::connect(&lifecycle, &VmLifecycleController::persistenceFailed, &window,
                     [&](const QString &vmId, const QString &error) {
        const int index = selectedIndex();
        if (index >= 0 && configs.at(index).id == vmId) {
            status->setText(status->text() +
                QStringLiteral("\n\nWarning: runtime state could not be saved: ") + error);
        }
    });

    QObject::connect(startButton, &QPushButton::clicked, &window, [&] {
        const int index = selectedIndex();
        if (index < 0)
            return;
        QString error;
        if (!lifecycle.start(configs.at(index), &error))
            QMessageBox::information(&window, QStringLiteral("Cannot start VM"), error);
        updateSelection();
    });

    QObject::connect(stopButton, &QPushButton::clicked, &window, [&] {
        const int index = selectedIndex();
        if (index < 0)
            return;
        QString error;
        if (!lifecycle.stop(configs.at(index).id, &error))
            QMessageBox::information(&window, QStringLiteral("Cannot stop VM"), error);
        updateSelection();
    });

    refresh();
    window.setCentralWidget(central);
    window.setStyleSheet(R"(
        QMainWindow, QWidget {
            background: #111318;
            color: #f2f3f5;
            font-family: "Segoe UI";
            font-size: 14px;
        }
        QListWidget, QLabel#statusLabel {
            background: #1b1f27;
            border: 1px solid #303744;
            border-radius: 10px;
            padding: 12px;
        }
        QListWidget::item { padding: 10px; border-radius: 6px; }
        QListWidget::item:selected { background: #343b49; }
        QPushButton {
            background: #343b49;
            border: 0;
            border-radius: 9px;
            padding: 12px 18px;
        }
        QPushButton:hover { background: #465164; }
        QPushButton:pressed { background: #29303b; }
        QPushButton:disabled { color: #858b96; background: #242832; }
        QLineEdit, QSpinBox {
            background: #1b1f27;
            border: 1px solid #424b5b;
            border-radius: 6px;
            padding: 7px;
        }
    )");

    window.show();

    // Run external QEMU probes off the GUI thread so a slow executable or
    // process startup cannot freeze the launcher.
    auto *hostWatcher = new QFutureWatcher<HostCapabilities>(&window);
    QObject::connect(hostWatcher, &QFutureWatcher<HostCapabilities>::finished,
                     &window, [hostWatcher, hostStatus, exportHostButton, recheckButton, setupButton, offerFirstSetup, &window, &configs, &backend] {
        const HostCapabilities capabilities = hostWatcher->result();
        const QString accelerator = capabilities.canUseWHPX()
            ? QStringLiteral("whpx")
            : (capabilities.canUseKVM() ? QStringLiteral("kvm")
                                        : QStringLiteral("tcg"));
        backend.setAccelerator(accelerator);
        hostStatus->setText(capabilities.summary());
        exportHostButton->setEnabled(true);
        recheckButton->setEnabled(true);
        hostWatcher->deleteLater();
        if (offerFirstSetup && configs.isEmpty()) {
            QTimer::singleShot(0, &window, [&window, &configs, setupButton] {
                if (!configs.isEmpty() || QApplication::activeModalWidget())
                    return;
                QMessageBox prompt(&window);
                prompt.setWindowTitle(QStringLiteral("First-time setup"));
                prompt.setText(QStringLiteral("No virtual machines are configured. Create your first VM now?"));
                prompt.setInformativeText(QStringLiteral("You can also open Setup assistant manually later."));
                auto *startSetup = prompt.addButton(QStringLiteral("Start setup"), QMessageBox::AcceptRole);
                auto *later = prompt.addButton(QStringLiteral("Ask next time"), QMessageBox::RejectRole);
                auto *skip = prompt.addButton(QStringLiteral("Do not ask again"), QMessageBox::ActionRole);
                prompt.setDefaultButton(startSetup);
                prompt.setEscapeButton(later);
                prompt.exec();
                if (prompt.clickedButton() == startSetup)
                    setupButton->click();
                else if (prompt.clickedButton() == skip) {
                    QSettings settings;
                    settings.setValue(QStringLiteral("setup/skipAutomaticPrompt"), true);
                    settings.sync();
                    if (settings.status() != QSettings::NoError)
                        QMessageBox::warning(&window, QStringLiteral("Setup preference"),
                            QStringLiteral("Could not save the setup preference."));
                }
            });
        }
    });
    hostWatcher->setFuture(QtConcurrent::run(&HostCapabilities::detect));

    return app.exec();
}
