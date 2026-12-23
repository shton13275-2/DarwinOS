#pragma once

#include <QObject>
#include <QString>
#include <functional>

class QemuAssetProvisioner final : public QObject
{
    Q_OBJECT
public:
    using Completion = std::function<void(bool, const QString &)>;

    explicit QemuAssetProvisioner(QObject *parent = nullptr);

    // Copies the shared OVMF_VARS template into a new per-VM writable file.
    // Existing destination files are never overwritten.
    static bool copyFirmwareVariablesTemplate(const QString &templatePath,
                                              const QString &destinationPath,
                                              QString *error = nullptr);

    // Creates a sparse qcow2 disk with qemu-img. Existing files are never overwritten.
    // sizeGiB is restricted to the VM configuration's supported 16..4096 GiB range.
    void createSystemDiskAsync(const QString &qemuImgExecutable,
                               const QString &destinationPath,
                               int sizeGiB,
                               Completion completion);
};
