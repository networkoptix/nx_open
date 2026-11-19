// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <thread>

#include <QtCore/QCoreApplication>

#include <gtest/gtest.h>

#include <api/http_client_pool.h>
#include <api/server_rest_connection.h>
#include <nx/network/http/buffer_source.h>
#include <nx/network/http/test_http_server.h>
#include <nx/network/socket_factory.h>
#include <nx/network/socket_global.h>
#include <nx/network/ssl/certificate.h>
#include <nx/network/system_socket.h>
#include <nx/vms/common/application_context.h>
#include <nx/vms/common/network/abstract_certificate_verifier.h>
#include <nx/vms/utils/abstract_session_token_helper.h>

namespace rest::test {

namespace {

class AcceptAnyCertificate: public nx::vms::common::AbstractCertificateVerifier
{
public:
    using AbstractCertificateVerifier::makeAdapterFunc;

    virtual nx::network::ssl::AdapterFunc makeAdapterFunc(
        const nx::Uuid& /*serverId*/, const nx::Url& /*url*/) override
    {
        return nx::network::ssl::kAcceptAnyCertificate;
    }
};

/** Runs `onRefresh` in place of the password dialog. */
class SessionTokenHelper: public nx::vms::common::AbstractSessionTokenHelper
{
public:
    std::function<void()> onRefresh;

    virtual RefreshResult refreshSession() override
    {
        onRefresh();
        return std::unexpected(RefreshError::internalError);
    }

    virtual QString password() const override { return {}; }
};

} // namespace

TEST(ServerConnection, pending_request_callback_is_called_on_destruction)
{
    nx::vms::common::ApplicationContext applicationContext;

    // Listens without accepting: a request to it never gets a reply.
    nx::network::TCPServerSocket server(AF_INET);
    ASSERT_TRUE(server.bind(nx::network::SocketAddress::anyPrivateAddress));
    ASSERT_TRUE(server.listen());

    nx::network::http::ClientPool clientPool;
    AcceptAnyCertificate certificateVerifier;
    auto connection = std::make_unique<ServerConnection>(&clientPool,
        nx::Uuid::createUuid(),
        nx::Uuid::createUuid(),
        &certificateVerifier,
        server.getLocalAddress(),
        nx::network::http::Credentials());

    std::optional<bool> success;
    connection->debug("delayS",
        "10",
        [&success](Status status, Handle /*handle*/, EmptyResponseType /*result*/)
        { success = static_cast<bool>(status); });

    connection.reset(); //< The default executor runs the callback inline.

    ASSERT_TRUE(success.has_value());
    ASSERT_FALSE(*success);
}

TEST(ServerConnection, request_waiting_for_a_session_refresh_gets_its_callback_on_destruction)
{
    using namespace nx::network::http;

    nx::vms::common::ApplicationContext applicationContext;

    nx::network::ssl::useRandomCertificate("server_rest_connection_ut");
    TestHttpServer server;
    ASSERT_TRUE(server.registerRequestProcessorFunc("/api/test",
        [](RequestContext, RequestProcessedHandler handler)
        {
            handler(RequestResult(StatusCode::unauthorized,
                std::make_unique<BufferSource>("application/json",
                    R"({"error":"13","errorId":"sessionExpired","errorString":"Expired"})")));
        }));
    ASSERT_TRUE(server.bindAndListen());

    ClientPool clientPool;
    AcceptAnyCertificate certificateVerifier;
    auto connection = std::make_unique<ServerConnection>(&clientPool,
        nx::Uuid::createUuid(),
        nx::Uuid::createUuid(),
        &certificateVerifier,
        server.serverAddress(),
        Credentials());

    // As a reconnect while the password dialog is open.
    const auto helper = std::make_shared<SessionTokenHelper>();
    helper->onRefresh = [&connection]()
    {
        connection.reset();
    };

    std::optional<bool> success;
    connection->sendRequest<ErrorOrEmpty>(
        Method::get,
        "/api/test",
        {},
        {},
        [&success](Status status, Handle /*handle*/, ErrorOrEmpty /*result*/)
        { success = static_cast<bool>(status); },
        {},
        helper);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (connection && std::chrono::steady_clock::now() < deadline)
    {
        QCoreApplication::processEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    ASSERT_FALSE(connection);
    ASSERT_TRUE(success.has_value());
    ASSERT_FALSE(*success);
}

TEST(ServerConnection, callback_called_by_the_destructor_can_use_the_connection)
{
    using namespace nx::network::http;

    nx::vms::common::ApplicationContext applicationContext;

    nx::network::ssl::useRandomCertificate("server_rest_connection_ut");
    TestHttpServer server;
    ASSERT_TRUE(server.registerRequestProcessorFunc("/api/test",
        [](RequestContext, RequestProcessedHandler handler)
        {
            handler(RequestResult(StatusCode::unauthorized,
                std::make_unique<BufferSource>("application/json",
                    R"({"error":"13","errorId":"sessionExpired","errorString":"Expired"})")));
        }));
    ASSERT_TRUE(server.bindAndListen());

    ClientPool clientPool;
    AcceptAnyCertificate certificateVerifier;
    const auto serverId = nx::Uuid::createUuid();
    auto connection = std::make_unique<ServerConnection>(&clientPool,
        serverId,
        nx::Uuid::createUuid(),
        &certificateVerifier,
        server.serverAddress(),
        Credentials());
    ServerConnection* const rawConnection = connection.get(); //< `connection` is null in reset().

    bool destroying = false;
    const auto helper = std::make_shared<SessionTokenHelper>();
    helper->onRefresh = [&connection, &destroying]()
    {
        destroying = true;
        connection.reset();
        destroying = false;
    };

    std::optional<bool> calledByTheDestructor;
    std::optional<nx::Uuid> serverIdInCallback;
    connection->sendRequest<ErrorOrEmpty>(
        Method::get,
        "/api/test",
        {},
        {},
        [&](Status, Handle, ErrorOrEmpty)
        {
            calledByTheDestructor = destroying;
            if (destroying)
                serverIdInCallback = rawConnection->serverId();
        },
        {},
        helper);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!calledByTheDestructor && std::chrono::steady_clock::now() < deadline)
    {
        QCoreApplication::processEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    ASSERT_EQ(std::optional(true), calledByTheDestructor);
    ASSERT_EQ(std::optional(serverId), serverIdInCallback);
}

} // namespace rest::test
