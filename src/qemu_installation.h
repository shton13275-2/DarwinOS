#pragma once
#include <QProcess>
#include <QStringList>

namespace QemuInstallation {
inline QStringList arguments() {
    return {QStringLiteral("install"),
            QStringLiteral("--id"), QStringLiteral("SoftwareFreedomConservancy.QEMU"),
            QStringLiteral("--exact"), QStringLiteral("--source"), QStringLiteral("winget"),
            QStringLiteral("--interactive")};
}
inline bool succeeded(int code, QProcess::ExitStatus status) {
    return status == QProcess::NormalExit && code == 0;
}
}
