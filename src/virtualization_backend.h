#pragma once

#include "vm_config.h"

#include <QString>
#include <functional>

enum class VmRuntimeState { Unknown, Unsupported, Stopped, Starting, Running, Stopping, Error };

struct BackendResult
{
    bool success = false;
    QString message;
};

class VirtualizationBackend
{
public:
    using Completion = std::function<void(const BackendResult &)>;

    virtual ~VirtualizationBackend() = default;
    virtual QString id() const = 0;
    virtual QString displayName() const = 0;
    virtual bool isAvailable(QString *reason = nullptr) const = 0;
    virtual VmRuntimeState state(const QString &vmId) const = 0;

    // Implementations must return promptly and invoke completion exactly once.
    // Work that can block belongs on a backend-owned worker/event loop.
    virtual void startAsync(const VmConfig &config, Completion completion) = 0;
    virtual void stopAsync(const QString &vmId, Completion completion) = 0;
};

class UnavailableBackend final : public VirtualizationBackend
{
public:
    QString id() const override;
    QString displayName() const override;
    bool isAvailable(QString *reason = nullptr) const override;
    VmRuntimeState state(const QString &vmId) const override;
    void startAsync(const VmConfig &config, Completion completion) override;
    void stopAsync(const QString &vmId, Completion completion) override;
};
