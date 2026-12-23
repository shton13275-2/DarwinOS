#include "vm_config.h"

bool VmConfig::isValid(QString *error) const
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    if (schemaVersion != 1)
        return fail(QStringLiteral("Unsupported configuration version."));
    if (id.trimmed().isEmpty())
        return fail(QStringLiteral("VM ID cannot be empty."));
    if (id.size() > 128)
        return fail(QStringLiteral("VM ID is too long."));
    if (name.trimmed().isEmpty())
        return fail(QStringLiteral("VM name cannot be empty."));
    if (name.size() > 64)
        return fail(QStringLiteral("VM name must be 64 characters or fewer."));
    if (cpuCores < 1 || cpuCores > 64)
        return fail(QStringLiteral("CPU cores must be between 1 and 64."));
    if (memoryMiB < 1024 || memoryMiB > 262144)
        return fail(QStringLiteral("Memory must be between 1024 and 262144 MiB."));
    if (diskGiB < 16 || diskGiB > 4096)
        return fail(QStringLiteral("Disk size must be between 16 and 4096 GiB."));

    if (error)
        error->clear();
    return true;
}
