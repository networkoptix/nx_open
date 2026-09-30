// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <list>
#include <optional>

#include <QtCore/QObject>

#include <core/resource/resource_fwd.h>
#include <nx/network/socket_common.h>
#include <nx/utils/url.h>
#include <nx/vms/api/data/module_information.h>

namespace nx::vms::discovery {

struct NX_VMS_COMMON_API ModuleEndpoint: api::ModuleInformationWithAddresses
{
    nx::network::SocketAddress endpoint;

    ModuleEndpoint(
        api::ModuleInformationWithAddresses old = {},
        nx::network::SocketAddress endpoint = {});

    bool operator==(const ModuleEndpoint& rhs) const = default;
};

NX_VMS_COMMON_API QString toString(const nx::vms::discovery::ModuleEndpoint& module);

/**
 * What the rest of the system asks of module discovery: which modules are reachable, at which
 * endpoint, and a way to point it at a new one. Manager implements it with HTTP probes and
 * multicast; a client that cannot open sockets of its own needs a different implementation.
 */
class NX_VMS_COMMON_API AbstractManager: public QObject
{
    Q_OBJECT

public:
    explicit AbstractManager(QObject* parent = nullptr): QObject(parent) {}
    virtual ~AbstractManager() override = default;

    /**
     * Starts discovery. With a Resource Pool, the endpoints of every Server in it are tracked
     * as they change.
     */
    virtual void start(QnResourcePool* resourcePool = nullptr) = 0;
    virtual void stop() = 0;

    virtual std::list<ModuleEndpoint> getAll() const = 0;
    virtual std::optional<nx::network::SocketAddress> getEndpoint(const nx::Uuid& id) const = 0;
    virtual std::optional<ModuleEndpoint> getModule(const nx::Uuid& id) const = 0;
    virtual void forgetModule(const nx::Uuid& id) = 0;

    /**
     * Try to find module on the specified endpoint.
     *
     * @param endpoint Socket address to search for module information on.
     * @param expectedId If the specified address is added to module's address list and the module
     *     is already found on a different address, then this address will not be used until the
     *     address in use is disconnected. If expectedId is not specified, the endpoint will be
     *     pinged just once.
     */
    virtual void checkEndpoint(
        nx::network::SocketAddress endpoint, nx::Uuid expectedId = nx::Uuid()) = 0;
    virtual void checkEndpoint(const nx::Url& url, nx::Uuid expectedId = nx::Uuid()) = 0;

    /**
     * Connects to discovery signals and notifies about existing modules.
     * This is a template method to support member function pointers with different class types.
     */
    template<typename Ptr, typename Found, typename Changed, typename Lost>
    void onSignals(Ptr ptr, Found foundSlot, Changed changedSlot, Lost lostSlot) const
    {
        connect(this, &AbstractManager::found, ptr, foundSlot);
        connect(this, &AbstractManager::changed, ptr, changedSlot);
        connect(this, &AbstractManager::lost, ptr, lostSlot);

        for (const auto& module: getAll())
            (ptr->*foundSlot)(module);
    }

signals:
    /** New reachable module is found. */
    void found(nx::vms::discovery::ModuleEndpoint module);

    /** Module information or active endpoint of reachable module is changed. */
    void changed(nx::vms::discovery::ModuleEndpoint module);

    /** Module connection is lost and could not be restored. */
    void lost(nx::Uuid information);
};

} // namespace nx::vms::discovery
