// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <future>
#include <tuple>

#include <gtest/gtest.h>

#include <nx/network/connection_cache.h>
#include <nx/network/system_socket.h>
#include <nx/utils/time.h>

namespace nx::network::test {

class ConnectionCache:
    public ::testing::Test
{
protected:
    virtual void SetUp() override
    {
        ASSERT_TRUE(m_server.bind(SocketAddress::anyPrivateAddress));
        ASSERT_TRUE(m_server.listen());
    }

    std::tuple<std::unique_ptr<AbstractStreamSocket>, std::unique_ptr<AbstractStreamSocket>>
        givenEstablishedConnection()
    {
        auto client = std::make_unique<TCPSocket>(AF_INET);
        EXPECT_TRUE(client->connect(m_server.getLocalAddress(), kNoTimeout));
        EXPECT_TRUE(client->setNonBlockingMode(true));

        auto serverConn = m_server.accept();
        EXPECT_TRUE(serverConn) << SystemError::getLastOSErrorText();

        return std::make_tuple(std::move(client), std::move(serverConn));
    }

    void saveConnectionInCache(const SocketAddress& endpoint,
        std::unique_ptr<AbstractStreamSocket> conn,
        std::optional<std::chrono::steady_clock::time_point> idleDeadline = std::nullopt)
    {
        m_cache.put({.addr = endpoint, .isTls = false}, std::move(conn), idleDeadline);
    }

    /** Looks the connection up in the cache and waits for the result. */
    std::unique_ptr<AbstractStreamSocket> takeConnectionFromCache(const SocketAddress& endpoint)
    {
        std::promise<std::unique_ptr<AbstractStreamSocket>> taken;
        m_cache.take({.addr = endpoint, .isTls = false},
            [&taken](std::unique_ptr<AbstractStreamSocket> connection)
            { taken.set_value(std::move(connection)); });
        return taken.get_future().get();
    }

    void assertConnectionIsRemovedFromCacheEventually(const SocketAddress&)
    {
        while (m_cache.size() > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(101));
    }

    std::size_t cacheSize() const { return m_cache.size(); }

    void setCacheExpirationTimeout(std::chrono::milliseconds period)
    {
        m_cache = network::ConnectionCache(period);
    }

private:
    network::ConnectionCache m_cache;
    TCPServerSocket m_server;
};

TEST_F(ConnectionCache, closed_connection_is_dropped)
{
    auto [clientConn, serverConn] = givenEstablishedConnection();
    const auto key = clientConn->getForeignAddress();
    saveConnectionInCache(key, std::move(clientConn));

    // Close connection.
    serverConn->pleaseStopSync();
    serverConn.reset();

    assertConnectionIsRemovedFromCacheEventually(key);
}

TEST_F(ConnectionCache, connection_is_closed_by_timeout)
{
    setCacheExpirationTimeout(std::chrono::milliseconds(500));

    auto [clientConn, serverConn] = givenEstablishedConnection();
    const auto key = clientConn->getForeignAddress();

    assertConnectionIsRemovedFromCacheEventually(key);
}

// The idle deadline lets a caller stop reusing a connection shortly before the peer closes it
// on its own, for example a server that announced "Keep-Alive: timeout=5". Time is synthetic
// here, so the tests do not wait for the deadline.

TEST_F(ConnectionCache, connection_is_returned_before_its_idle_deadline)
{
    nx::utils::test::ScopedSyntheticMonotonicTime syntheticTime;

    auto [clientConn, serverConn] = givenEstablishedConnection();
    const auto key = clientConn->getForeignAddress();
    saveConnectionInCache(
        key, std::move(clientConn), nx::utils::monotonicTime() + std::chrono::seconds(4));

    syntheticTime.applyRelativeShift(std::chrono::seconds(3));

    ASSERT_NE(nullptr, takeConnectionFromCache(key));
}

TEST_F(ConnectionCache, connection_is_not_returned_after_its_idle_deadline)
{
    nx::utils::test::ScopedSyntheticMonotonicTime syntheticTime;

    auto [clientConn, serverConn] = givenEstablishedConnection();
    const auto key = clientConn->getForeignAddress();
    saveConnectionInCache(
        key, std::move(clientConn), nx::utils::monotonicTime() + std::chrono::seconds(4));

    syntheticTime.applyRelativeShift(std::chrono::seconds(5));

    ASSERT_EQ(nullptr, takeConnectionFromCache(key));
    // The expired entry is removed, not just skipped.
    ASSERT_EQ(0U, cacheSize());
}

TEST_F(ConnectionCache, connection_without_idle_deadline_is_returned_until_cache_expiration)
{
    nx::utils::test::ScopedSyntheticMonotonicTime syntheticTime;

    auto [clientConn, serverConn] = givenEstablishedConnection();
    const auto key = clientConn->getForeignAddress();
    saveConnectionInCache(key, std::move(clientConn));

    // Longer than any idle deadline above, shorter than the cache's default expiration.
    syntheticTime.applyRelativeShift(std::chrono::seconds(30));

    ASSERT_NE(nullptr, takeConnectionFromCache(key));
}

} // namespace nx::network::test
