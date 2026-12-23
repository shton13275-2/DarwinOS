#include "virtualization_backend.h"

QString UnavailableBackend::id() const
{
    return QStringLiteral("unavailable");
}

QString UnavailableBackend::displayName() const
{
    return QStringLiteral("No virtualization backend");
}

bool UnavailableBackend::isAvailable(QString *reason) const
{
    if (reason)
        *reason = QStringLiteral(
            "No supported virtualization backend is connected to DarwinOS Lite.");
    return false;
}

VmRuntimeState UnavailableBackend::state(const QString &vmId) const
{
    Q_UNUSED(vmId);
    return VmRuntimeState::Unsupported;
}

BackendResult UnavailableBackend::start(const VmConfig &config)
{
    Q_UNUSED(config);
    return {false, QStringLiteral(
        "Cannot start this VM: no supported virtualization backend is available.")};
}

BackendResult UnavailableBackend::stop(const QString &vmId)
{
    Q_UNUSED(vmId);
    return {false, QStringLiteral(
        "Cannot stop this VM: no supported virtualization backend is available.")};
}
