#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QStringList>

// Locate the x86_64 QEMU executable without requiring the installer to modify PATH.
// DARWINOS_QEMU_PATH is an explicit override for non-standard installations.
inline QString findQemuExecutable()
{
    QStringList candidates;
    const QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QString overridePath = environment.value(QStringLiteral("DARWINOS_QEMU_PATH")).trimmed();
    if (!overridePath.isEmpty())
        candidates.append(overridePath);

#ifdef Q_OS_WIN
    candidates.append(QStringLiteral("C:/Program Files/qemu/qemu-system-x86_64.exe"));
    candidates.append(QStringLiteral("C:/Program Files (x86)/qemu/qemu-system-x86_64.exe"));
    const QString executableName = QStringLiteral("qemu-system-x86_64.exe");
#else
    const QString executableName = QStringLiteral("qemu-system-x86_64");
#endif

    const QString appDir = QCoreApplication::applicationDirPath();
    candidates.append(QDir(appDir).filePath(executableName));
    candidates.append(QDir(appDir).filePath(QStringLiteral("qemu/") + executableName));
    candidates.append(QDir(appDir).filePath(QStringLiteral("bin/") + executableName));

    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.exists() && info.isFile() && info.isExecutable())
            return info.absoluteFilePath();
    }

    return QStandardPaths::findExecutable(executableName);
}
