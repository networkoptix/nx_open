// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <optional>

#include <core/resource/resource_fwd.h>
#include <nx/network/retry_timer.h>
#include <nx/utils/impl_ptr.h>
#include <nx/utils/url.h>

#include "abstract_manager.h"

namespace nx::vms::discovery {

/**
 * Discovers VMS modules, notifies their module information and availability changes.
 *
 * - Searches server for endpoints by multicasts, resource pool and interface methods.
 * - Tries to maintain connection to each module and access up-to-date module information.
 * - Notifies about availability or module information changes (in server mode).
 */
class NX_VMS_COMMON_API Manager: public AbstractManager
{
    Q_OBJECT
    using base_type = AbstractManager;

public:
    struct ServerModeInfo
    {
        nx::Uuid peerId;
        nx::Uuid auditId;
        bool multicastDiscoveryAllowed = true;
    };

    /**
     * Create client-mode manager, which only discovers media servers.
     */
    Manager(QObject* parent = nullptr);

    /**
     * Create server-mode manager, which discovers other servers and also broadcasts info about
     * itself if allowed.
     */
    Manager(ServerModeInfo serverModeInfo, QObject* parent = nullptr);

    virtual ~Manager() override;

    /**
     * Server-mode control, defining if multicasts can be sent.
     */
    void setMulticastDiscoveryAllowed(bool value);

    /** Sets moduleInformation to multicast, starts multicast process if not running yet. */
    void setMulticastInformation(const api::ModuleInformationWithAddresses& information);

    void setReconnectPolicy(nx::network::RetryPolicy value);
    void setUpdateInterfacesInterval(std::chrono::milliseconds value);
    void setMulticastInterval(std::chrono::milliseconds value);

    virtual void start(QnResourcePool* resourcePool = nullptr) override;

    /**
     * Start checking provided urls only.
     */
    void startModuleConnectorOnly();

    virtual void stop() override;

    virtual std::list<ModuleEndpoint> getAll() const override;
    virtual std::optional<nx::network::SocketAddress> getEndpoint(
        const nx::Uuid& id) const override;
    virtual std::optional<ModuleEndpoint> getModule(const nx::Uuid& id) const override;
    virtual void forgetModule(const nx::Uuid& id) override;

    virtual void checkEndpoint(
        nx::network::SocketAddress endpoint, nx::Uuid expectedId = nx::Uuid()) override;
    virtual void checkEndpoint(const nx::Url& url, nx::Uuid expectedId = nx::Uuid()) override;

signals:
    /** Found the module with the same UUID as we are. */
    void conflict(
        std::chrono::microseconds timestamp,
        const nx::vms::discovery::ModuleEndpoint& module);

private:
    void updateEndpoints(const QnMediaServerResourcePtr& server);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::discovery
