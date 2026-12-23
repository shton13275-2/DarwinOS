#include "qemu_asset_provisioner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QUuid>
#include <memory>

QemuAssetProvisioner::QemuAssetProvisioner(QObject *parent)
    : QObject(parent)
{
}

bool QemuAssetProvisioner::copyFirmwareVariablesTemplate(const QString &templatePath,
                                                           const QString &destinationPath,
                                                           QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    const QFileInfo source(templatePath);
    if (!source.exists() || !source.isFile() || !source.isReadable())
        return fail(QStringLiteral("OVMF variables template is missing or unreadable: %1")
                        .arg(templatePath));

    if (destinationPath.trimmed().isEmpty())
        return fail(QStringLiteral("OVMF variables destination cannot be empty."));

    const QFileInfo destination(destinationPath);
    if (destination.exists())
        return fail(QStringLiteral("Refusing to overwrite existing OVMF variables: %1")
                        .arg(destinationPath));

    if (!QDir().mkpath(destination.absolutePath()))
        return fail(QStringLiteral("Could not create VM directory: %1")
                        .arg(destination.absolutePath()));

    const QString temporaryPath =
        destinationPath + QStringLiteral(".tmp-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);

    if (!QFile::copy(source.absoluteFilePath(), temporaryPath))
        return fail(QStringLiteral("Could not copy OVMF variables template to temporary file."));

    if (QFile::exists(destinationPath) || !QFile::rename(temporaryPath, destinationPath)) {
        QFile::remove(temporaryPath);
        return fail(QStringLiteral("Could not publish per-VM OVMF variables file without overwriting an existing file."));
    }

    if (error)
        error->clear();
    return true;
}

void QemuAssetProvisioner::createSystemDiskAsync(const QString &qemuImgExecutable,
                                                  const QString &destinationPath,
                                                  int sizeGiB,
                                                  Completion completion)
{
    const auto fail = [&completion](const QString &message) {
        if (completion)
            completion(false, message);
    };

    if (qemuImgExecutable.trimmed().isEmpty()) {
        fail(QStringLiteral("qemu-img executable path is empty."));
        return;
    }
    if (sizeGiB < 16 || sizeGiB > 4096) {
        fail(QStringLiteral("System disk size must be between 16 and 4096 GiB."));
        return;
    }
    if (destinationPath.trimmed().isEmpty()) {
        fail(QStringLiteral("System disk destination cannot be empty."));
        return;
    }

    const QFileInfo destination(destinationPath);
    if (destination.exists()) {
        fail(QStringLiteral("Refusing to overwrite existing system disk: %1")
                 .arg(destinationPath));
        return;
    }
    if (!QDir().mkpath(destination.absolutePath())) {
        fail(QStringLiteral("Could not create VM directory: %1")
                 .arg(destination.absolutePath()));
        return;
    }

    const QString temporaryPath =
        destinationPath + QStringLiteral(".creating-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto *process = new QProcess(this);
    auto completed = std::make_shared<bool>(false);
    const auto finish = [process, completed, completion, temporaryPath]
                        (bool success, const QString &message) {
        if (*completed)
            return;
        *completed = true;
        if (!success) {
            QFile::remove(temporaryPath);
            if (completion)
                completion(false, message);
            process->deleteLater();
            return;
        }

        // Publish only a fully-created disk, and never replace a file created
        // by another operation after our initial existence check.
        if (QFileInfo::exists(temporaryPath)
            && !QFileInfo::exists(temporaryPath.left(temporaryPath.lastIndexOf(QStringLiteral(".creating-"))))
            && QFile::rename(temporaryPath,
                             temporaryPath.left(temporaryPath.lastIndexOf(QStringLiteral(".creating-"))))) {
            if (completion)
                completion(true, QStringLiteral("Sparse qcow2 system disk created."));
        } else {
            QFile::remove(temporaryPath);
            if (completion)
                completion(false, QStringLiteral("Could not publish qcow2 disk without overwriting an existing file."));
        }
        process->deleteLater();
    };

    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [finish, process](int exitCode, QProcess::ExitStatus exitStatus) {
        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            finish(true, QString());
            return;
        }
        const QString diagnostic = QString::fromLocal8Bit(process->readAllStandardError()).trimmed();
        finish(false, diagnostic.isEmpty()
                           ? QStringLiteral("qemu-img failed with exit code %1.").arg(exitCode)
                           : diagnostic.left(2000));
    });

    connect(process, &QProcess::errorOccurred, this,
            [finish, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false, QStringLiteral("Could not start qemu-img: %1").arg(process->errorString()));
    });

    process->setProgram(qemuImgExecutable);
    process->setArguments({QStringLiteral("create"),
                           QStringLiteral("-f"), QStringLiteral("qcow2"),
                           temporaryPath, QStringLiteral("%1G").arg(sizeGiB)});
    process->start();
}
