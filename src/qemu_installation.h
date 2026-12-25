#pragma once
#include <QProcess>
#include <QStringList>

namespace QemuInstallation {
class State {
public:
    bool begin() {
        if (running_) return false;
        running_ = true;
        return true;
    }
    bool finish() {
        if (!running_) return false;
        running_ = false;
        return true;
    }
    bool running() const { return running_; }
private:
    bool running_ = false;
};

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
