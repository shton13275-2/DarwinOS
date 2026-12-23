#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("DarwinOS Lite");
    QApplication::setOrganizationName("DarwinOS");

    QMainWindow window;
    window.setWindowTitle("DarwinOS Lite");
    window.resize(720, 460);

    auto *central = new QWidget(&window);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(36, 32, 36, 32);
    layout->setSpacing(18);

    auto *title = new QLabel("DarwinOS Lite", central);
    QFont titleFont = title->font();
    titleFont.setPointSize(24);
    titleFont.setBold(true);
    title->setFont(titleFont);

    auto *subtitle = new QLabel(
        "A lightweight launcher prototype", central);

    auto *status = new QLabel(
        "Virtual machine: Not configured", central);
    status->setObjectName("statusLabel");

    auto *startButton = new QPushButton("START", central);
    startButton->setMinimumHeight(44);

    auto *settingsButton = new QPushButton("Settings", central);

    layout->addWidget(title);
    layout->addWidget(subtitle);
    layout->addSpacing(24);
    layout->addWidget(status);
    layout->addStretch();
    layout->addWidget(startButton);
    layout->addWidget(settingsButton);

    QObject::connect(startButton, &QPushButton::clicked, &window, [&window] {
        QMessageBox::information(
            &window,
            "DarwinOS Lite",
            "No virtual machine is configured yet.\n"
            "VM integration will be implemented in a later milestone.");
    });

    QObject::connect(settingsButton, &QPushButton::clicked, &window, [&window] {
        QMessageBox::information(
            &window,
            "Settings",
            "Configuration options are not available in this prototype yet.");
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
    )");

    window.show();
    return app.exec();
}
