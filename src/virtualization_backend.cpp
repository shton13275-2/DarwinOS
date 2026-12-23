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

void UnavailableBackend::startAsync(const VmConfig &config, Completion completion)
{
    Q_UNUSED(config);
    if (completion) {
        completion({false, QStringLiteral(
            "Cannot start this VM: no supported virtualization backend is available.")});
    }
}

void UnavailableBackend::stopAsync(const QString &vmId, Completion completion)
{
    Q_UNUSED(vmId);
    if (completion) {
        completion({false, QStringLiteral(
            "Cannot stop this VM: no supported virtualization backend is available.")});
    }
}
