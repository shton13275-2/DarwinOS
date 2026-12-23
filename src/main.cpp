#include "config_store.h"

#include <QApplication>
#include <QDialog>
#include <QFormLayout>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

namespace
{
class VmSettingsDialog final : public QDialog
{
public:
    explicit VmSettingsDialog(const VmConfig &config, QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setWindowTitle(QStringLiteral("VM Settings"));
        setMinimumWidth(380);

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
        layout->addLayout(form);

        auto *saveButton = new QPushButton(QStringLiteral("Save"), this);
        auto *cancelButton = new QPushButton(QStringLiteral("Cancel"), this);
        auto *buttons = new QHBoxLayout();
        buttons->addStretch();
        buttons->addWidget(cancelButton);
        buttons->addWidget(saveButton);
        layout->addLayout(buttons);

        connect(saveButton, &QPushButton::clicked, this, [this] {
            accept();
        });
        connect(cancelButton, &QPushButton::clicked, this, [this] {
            reject();
        });
    }

    VmConfig config() const
    {
        VmConfig result;
        result.name = nameEdit->text().trimmed();
        result.cpuCores = cpuSpin->value();
        result.memoryMiB = memorySpin->value();
        result.diskGiB = diskSpin->value();
        return result;
    }

private:
    QLineEdit *nameEdit = nullptr;
    QSpinBox *cpuSpin = nullptr;
    QSpinBox *memorySpin = nullptr;
    QSpinBox *diskSpin = nullptr;
};

QString configSummary(const VmConfig &config)
{
    return QStringLiteral("%1\n%2 CPU cores  •  %3 MiB RAM  •  %4 GiB disk")
        .arg(config.name)
        .arg(config.cpuCores)
        .arg(config.memoryMiB)
        .arg(config.diskGiB);
}
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("DarwinOS Lite"));
    QApplication::setOrganizationName(QStringLiteral("DarwinOS"));

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("DarwinOS Lite"));
    window.resize(720, 480);

    auto *central = new QWidget(&window);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(36, 32, 36, 32);
    layout->setSpacing(18);

    auto *title = new QLabel(QStringLiteral("DarwinOS Lite"), central);
    QFont titleFont = title->font();
    titleFont.setPointSize(24);
    titleFont.setBold(true);
    title->setFont(titleFont);

    auto *subtitle = new QLabel(
        QStringLiteral("A lightweight launcher prototype"), central);

    auto *status = new QLabel(central);
    status->setObjectName(QStringLiteral("statusLabel"));
    status->setWordWrap(true);

    auto *startButton = new QPushButton(QStringLiteral("START"), central);
    startButton->setMinimumHeight(44);
    auto *settingsButton = new QPushButton(QStringLiteral("VM Settings"), central);

    layout->addWidget(title);
    layout->addWidget(subtitle);
    layout->addSpacing(24);
    layout->addWidget(status);
    layout->addStretch();
    layout->addWidget(startButton);
    layout->addWidget(settingsButton);

    VmConfig currentConfig;
    bool configured = ConfigStore::load(&currentConfig);

    const auto refreshStatus = [&] {
        if (configured) {
            status->setText(QStringLiteral("Configuration saved\n") +
                            configSummary(currentConfig));
            startButton->setEnabled(true);
        } else {
            status->setText(QStringLiteral("Virtual machine: Not configured"));
            startButton->setEnabled(false);
        }
    };
    refreshStatus();

    QObject::connect(settingsButton, &QPushButton::clicked, &window, [&] {
        VmSettingsDialog dialog(currentConfig, &window);
        if (dialog.exec() != QDialog::Accepted)
            return;

        const VmConfig candidate = dialog.config();
        QString error;
        if (!candidate.isValid(&error)) {
            QMessageBox::warning(&window, QStringLiteral("Invalid settings"), error);
            return;
        }
        if (!ConfigStore::save(candidate, &error)) {
            QMessageBox::critical(&window, QStringLiteral("Save failed"), error);
            return;
        }

        currentConfig = candidate;
        configured = true;
        refreshStatus();
        QMessageBox::information(
            &window,
            QStringLiteral("Settings saved"),
            QStringLiteral("VM configuration was saved successfully."));
    });

    QObject::connect(startButton, &QPushButton::clicked, &window, [&] {
        QMessageBox::information(
            &window,
            QStringLiteral("Virtualization unavailable"),
            QStringLiteral("The VM settings are saved, but no virtualization "
                           "backend is connected yet. The VM has not been started."));
    });

    window.setCentralWidget(central);
    window.setStyleSheet(R"(
        QMainWindow, QWidget {
            background: #111318;
            color: #f2f3f5;
            font-family: "Segoe UI";
            font-size: 14px;
        }
        QLabel#statusLabel {
            background: #1b1f27;
            border: 1px solid #303744;
            border-radius: 10px;
            padding: 16px;
        }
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
    return app.exec();
}
