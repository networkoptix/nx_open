// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <memory>
#include <optional>

#include <stddef.h>

#include <nx/network/abstract_socket.h>
#include <nx/network/socket_common.h>

namespace nx::network {

/**
 * Keeps opened connections associated with addresses.
 */
class NX_NETWORK_API ConnectionCache
{
public:
    /**
     * Connections will be deleted from the cache after this period of inactivity.
     */
    static constexpr std::chrono::milliseconds kDefaultExpirationPeriod = std::chrono::minutes(1);

    explicit ConnectionCache(
        std::chrono::milliseconds expirationPeriod = kDefaultExpirationPeriod);

    ~ConnectionCache() noexcept;

    ConnectionCache(ConnectionCache&&) noexcept;
    ConnectionCache& operator=(ConnectionCache&&) noexcept;

    struct ConnectionInfo
    {
        bool operator==(const ConnectionInfo&) const = default;

        const SocketAddress addr;
        const bool isTls;
    };

    /**
     * Puts opened connection into the cache.
     * @param addr Address of connected peer and its TLS status.
     * @param socket Socket associated with an opened connection.
     * @param idleDeadline Moment (on the nx::utils::monotonicTime() clock) after which the
     *     connection must not be reused. It is meant for peers that close idle keep-alive
     *     connections on their own after a known timeout, for example a server that sends
     *     "Keep-Alive: timeout=5". Handing out such a connection close to that timeout is a race:
     *     the request may reach the peer after it has closed the connection, and the request then
     *     fails without a response. The caller computes the deadline with a safety margin
     *     before the peer's timeout. Without a deadline, only the cache-wide expiration period
     *     applies.
     */
    void put(ConnectionInfo addr,
        std::unique_ptr<AbstractStreamSocket> socket,
        std::optional<std::chrono::steady_clock::time_point> idleDeadline = std::nullopt);

    /**
     * Gets an opened connection from the cache if exists.
     * A connection whose idle deadline (see put()) has passed is closed and not returned, so
     * the lookup reports a miss and the caller opens a new connection.
     * @param info Address of a peer and its TLS status.
     * @param handler Callback function that is called when the cache lookup completes.
     */
    void take(
        const ConnectionInfo& info,
        nx::MoveOnlyFunc<void(std::unique_ptr<AbstractStreamSocket>)> handler);

    /**
     * Returns the number of elements in the cache.
     * @return Number of elements in the cache.
     */
    size_t size() const;

private:
    void startMonitoringConnection(const ConnectionInfo& addr, AbstractStreamSocket* conn);

private:
    class Private;
    std::unique_ptr<Private> d;
};

} // namespace nx::network
