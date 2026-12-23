#pragma once

#include "vm_config.h"
#include <QString>

enum class VmRuntimeState { Unknown, Unsupported, Stopped, Starting, Running, Stopping, Error };

struct BackendResult
{
    bool success = false;
    QString message;
};

class VirtualizationBackend
{
public:
    virtual ~VirtualizationBackend() = default;
    virtual QString id() const = 0;
    virtual QString displayName() const = 0;
    virtual bool isAvailable(QString *reason = nullptr) const = 0;
    virtual VmRuntimeState state(const QString &vmId) const = 0;
    virtual BackendResult start(const VmConfig &config) = 0;
    virtual BackendResult stop(const QString &vmId) = 0;
};

class UnavailableBackend final : public VirtualizationBackend
{
public:
    QString id() const override;
    QString displayName() const override;
    bool isAvailable(QString *reason = nullptr) const override;
    VmRuntimeState state(const QString &vmId) const override;
    BackendResult start(const VmConfig &config) override;
    BackendResult stop(const QString &vmId) override;
};
