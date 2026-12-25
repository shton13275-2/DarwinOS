#pragma once
#include <QProcess>
#include <QByteArray>
#include <QStringList>

namespace QemuInstallation {
inline void appendOutput(QByteArray &buffer, const QByteArray &chunk) {
    constexpr qsizetype limit = 64 * 1024;
    buffer.append(chunk);
    if (buffer.size() > limit)
        buffer.remove(0, buffer.size() - limit);
}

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
