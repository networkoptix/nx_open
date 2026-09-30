// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <QtCore/QUrlQuery>

#include <api/runtime_info_manager.h>
#include <nx/network/http/custom_headers.h>
#include <nx/p2p/client/client_message_bus.h>
#include <nx/p2p/p2p_connection_base.h>
#include <nx/p2p/p2p_serialization.h>
#include <nx/utils/test_support/sync_queue.h>
#include <nx/vms/api/protocol_version.h>
#include <nx/vms/common/system_context.h>
#include <nx/vms/common/system_settings.h>
#include <transaction/json_transaction_serializer.h>
#include <transaction/ubjson_transaction_serializer.h>

namespace nx::p2p::client::test {

using namespace std::chrono;
using namespace nx::vms::api;
using Failure = ClientBusTransport::Failure;

/** TestSyncQueue hides the timed pop, which is what a check for nothing happening needs. */
template<typename T>
std::optional<T> popWithin(nx::utils::TestSyncQueue<T>& queue, milliseconds timeout)
{
    return static_cast<nx::utils::SyncQueue<T>&>(queue).pop(timeout);
}

/** What the bus did to its transport, recorded for the test thread. */
struct TransportLog
{
    nx::utils::TestSyncQueue<ClientBusTransport::Request> opened;
    nx::utils::TestSyncQueue<nx::Buffer> sent;

    nx::Mutex mutex;
    QPointer<QObject> context;
    ClientBusTransport::Handlers handlers;
};

class FakeTransport: public ClientBusTransport
{
public:
    explicit FakeTransport(std::shared_ptr<TransportLog> log): m_log(std::move(log)) {}

    virtual void open(Request request, QObject* context, Handlers handlers) override
    {
        {
            NX_MUTEX_LOCKER lock(&m_log->mutex);
            m_log->context = context;
            m_log->handlers = std::move(handlers);
        }
        m_log->opened.push(std::move(request));
    }

    virtual void send(nx::Buffer message) override { m_log->sent.push(std::move(message)); }

private:
    std::shared_ptr<TransportLog> m_log;
};

class ClientMessageBusTest: public ::testing::Test
{
protected:
    ClientMessageBusTest(): m_context(nx::vms::common::SystemContext::Mode::client, m_localId)
    {
        m_context.runtimeInfoManager()->updateLocalItem(
            [this](auto* info)
            {
                info->uuid = m_localId;
                info->data.peer.id = m_localId;
                info->data.peer.instanceId = nx::Uuid::createUuid();
                info->data.peer.peerType = PeerType::desktopClient;
                info->data.peer.dataFormat = Qn::SerializationFormat::json;
                return true;
            });

        ClientMessageBus::setTransportFactory([log = m_log](nx::network::ssl::AdapterFunc)
            { return std::make_unique<FakeTransport>(log); });

        m_bus = std::make_unique<ClientMessageBus>(
            &m_context, PeerType::desktopClient, &m_jsonSerializer, &m_ubjsonSerializer);

        QObject::connect(
            m_bus.get(),
            &ClientMessageBus::peerFound,
            m_bus.get(),
            [this](nx::Uuid id, PeerType) { m_found.push(id); },
            Qt::DirectConnection);
        QObject::connect(
            m_bus.get(),
            &ClientMessageBus::peerLost,
            m_bus.get(),
            [this](nx::Uuid id, PeerType) { m_lost.push(id); },
            Qt::DirectConnection);
        QObject::connect(
            m_bus.get(),
            &ClientMessageBus::remotePeerError,
            m_bus.get(),
            [this](nx::Uuid id) { m_errors.push(id); },
            Qt::DirectConnection);
        QObject::connect(
            m_bus.get(),
            &ClientMessageBus::remotePeerUnauthorized,
            m_bus.get(),
            [this](nx::Uuid id, nx::network::rest::AuthResult) { m_unauthorized.push(id); },
            Qt::DirectConnection);

        m_bus->start();
    }

    ~ClientMessageBusTest()
    {
        m_bus.reset();
        ClientMessageBus::setTransportFactory({});
    }

    ClientBusTransport::Request connect()
    {
        const nx::network::http::Credentials credentials(
            nx::network::http::BearerAuthToken("token-1"));
        m_bus->addOutgoingConnectionToPeer(
            m_serverId, PeerType::server, nx::Url("https://127.0.0.1:7001"), credentials);
        return m_log->opened.pop();
    }

    /** Answers the pending open() on the bus thread, as a transport would. */
    void answer(Failure failure, ClientBusTransport::Response response)
    {
        runInBusThread([&]() { m_log->handlers.opened(failure, std::move(response)); });
    }

    void closeFromServer()
    {
        runInBusThread([&]() { m_log->handlers.closed(); });
    }

    ClientBusTransport::Response upgradeFrom(nx::Uuid serverId, int protoVersion)
    {
        PeerDataEx server;
        server.id = serverId;
        server.instanceId = nx::Uuid::createUuid();
        server.peerType = PeerType::server;
        server.dataFormat = Qn::SerializationFormat::json;
        server.protoVersion = protoVersion;

        ClientBusTransport::Response response;
        response.statusCode = nx::network::http::StatusCode::switchingProtocols;
        response.connected = true;
        serializePeerData(response.headers, server, Qn::SerializationFormat::json);
        return response;
    }

    template<typename Func>
    void runInBusThread(Func func)
    {
        QPointer<QObject> context;
        {
            NX_MUTEX_LOCKER lock(&m_log->mutex);
            context = m_log->context;
        }
        ASSERT_TRUE(context);
        QMetaObject::invokeMethod(context, func, Qt::BlockingQueuedConnection);
    }

protected:
    const nx::Uuid m_localId = nx::Uuid::createUuid();
    const nx::Uuid m_serverId = nx::Uuid::createUuid();
    nx::vms::common::SystemContext m_context;
    ec2::QnJsonTransactionSerializer m_jsonSerializer;
    ec2::QnUbjsonTransactionSerializer m_ubjsonSerializer;
    std::shared_ptr<TransportLog> m_log = std::make_shared<TransportLog>();
    std::unique_ptr<ClientMessageBus> m_bus;

    nx::utils::TestSyncQueue<nx::Uuid> m_found;
    nx::utils::TestSyncQueue<nx::Uuid> m_lost;
    nx::utils::TestSyncQueue<nx::Uuid> m_errors;
    nx::utils::TestSyncQueue<nx::Uuid> m_unauthorized;
};

TEST_F(ClientMessageBusTest, handshake_carries_the_peer_identity)
{
    const auto request = connect();

    EXPECT_EQ(ConnectionBase::kWebsocketUrlPath, request.url.path());
    EXPECT_EQ("json", QUrlQuery(request.url.query()).queryItemValue("format"));
    EXPECT_TRUE(request.textFrames);
    ASSERT_TRUE(request.credentials);
    EXPECT_EQ("token-1", request.credentials->authToken.value);

    const auto peer = deserializePeerData(request.headers, Qn::SerializationFormat::json);
    EXPECT_EQ(m_localId, peer.id);
    EXPECT_EQ(PeerType::desktopClient, peer.peerType);
    EXPECT_EQ(nx::vms::api::protocolVersion(), peer.protoVersion);

    EXPECT_TRUE(request.headers.contains(Qn::EC2_RUNTIME_GUID_HEADER_NAME));
    EXPECT_TRUE(request.headers.contains(Qn::EC2_CONNECTION_GUID_HEADER_NAME));
    EXPECT_EQ("true",
        nx::network::http::getHeaderValue(request.headers, Qn::EC2_PING_ENABLED_HEADER_NAME));
}

TEST_F(ClientMessageBusTest, server_is_found_when_connected_and_lost_when_closed)
{
    connect();
    answer(Failure::none, upgradeFrom(m_serverId, nx::vms::api::protocolVersion()));
    EXPECT_EQ(m_serverId, m_found.pop());
    EXPECT_EQ(QSet<nx::Uuid>{m_serverId}, m_bus->directlyConnectedServerPeers());

    closeFromServer();
    EXPECT_EQ(m_serverId, m_lost.pop());
    EXPECT_EQ(m_serverId, m_errors.pop());
    EXPECT_TRUE(m_bus->directlyConnectedServerPeers().isEmpty());

    // The connection is made again.
    m_log->opened.pop();
}

TEST_F(ClientMessageBusTest, site_without_websocket_gets_the_http_handshake)
{
    m_context.globalSettings()->setWebSocketEnabled(false);
    const auto request = connect();
    EXPECT_EQ(ConnectionBase::kHttpHandshakeUrlPath, request.url.path());
}

TEST_F(ClientMessageBusTest, a_transport_that_cannot_carry_messages_is_an_error)
{
    connect();
    auto response = upgradeFrom(m_serverId, nx::vms::api::protocolVersion());
    response.connected = false;
    answer(Failure::none, std::move(response));
    EXPECT_EQ(m_serverId, m_errors.pop());
    EXPECT_TRUE(m_found.isEmpty());
}

TEST_F(ClientMessageBusTest, another_server_answering_is_an_error)
{
    connect();
    answer(Failure::none, upgradeFrom(nx::Uuid::createUuid(), nx::vms::api::protocolVersion()));
    EXPECT_EQ(m_serverId, m_errors.pop());
    EXPECT_TRUE(m_found.isEmpty());
}

TEST_F(ClientMessageBusTest, unauthorized_is_reported_and_not_retried_at_once)
{
    connect();

    ClientBusTransport::Response response;
    response.statusCode = nx::network::http::StatusCode::unauthorized;
    response.headers.emplace(Qn::AUTH_RESULT_HEADER_NAME, "Auth_WrongPassword");
    answer(Failure::none, std::move(response));

    EXPECT_EQ(m_serverId, m_unauthorized.pop());
    EXPECT_TRUE(m_errors.isEmpty());

    // Well past the minimum interval between attempts.
    EXPECT_FALSE(popWithin(m_log->opened, 3s));
}

TEST_F(ClientMessageBusTest, answer_arriving_after_removal_is_no_error)
{
    connect();

    // The answer was on its way when the connection was removed.
    runInBusThread(
        [&]()
        {
            m_bus->removeOutgoingConnectionFromPeer(m_serverId);
            m_log->handlers.opened(
                Failure::none, upgradeFrom(m_serverId, nx::vms::api::protocolVersion()));
        });

    EXPECT_FALSE(popWithin(m_errors, 500ms));
    EXPECT_TRUE(m_found.isEmpty());
}

TEST_F(ClientMessageBusTest, close_arriving_after_removal_is_no_error)
{
    connect();
    answer(Failure::none, upgradeFrom(m_serverId, nx::vms::api::protocolVersion()));
    m_found.pop();

    runInBusThread(
        [&]()
        {
            m_bus->removeOutgoingConnectionFromPeer(m_serverId);
            m_log->handlers.closed();
        });

    EXPECT_EQ(m_serverId, m_lost.pop());
    EXPECT_FALSE(popWithin(m_errors, 500ms));
}

TEST_F(ClientMessageBusTest, dropped_connection_is_not_made_again)
{
    connect();
    answer(Failure::none, upgradeFrom(m_serverId, nx::vms::api::protocolVersion()));
    m_found.pop();

    m_bus->dropConnections();
    EXPECT_EQ(m_serverId, m_lost.pop());
    EXPECT_TRUE(m_errors.isEmpty());

    // Well past the minimum interval between attempts.
    EXPECT_FALSE(popWithin(m_log->opened, 3s));
}

TEST_F(ClientMessageBusTest, another_server_replaces_the_connection)
{
    connect();
    answer(Failure::none, upgradeFrom(m_serverId, nx::vms::api::protocolVersion()));
    m_found.pop();

    const auto otherServerId = nx::Uuid::createUuid();
    m_bus->addOutgoingConnectionToPeer(
        otherServerId, PeerType::server, nx::Url("https://127.0.0.2:7001"), std::nullopt);
    EXPECT_EQ(m_serverId, m_lost.pop());

    m_log->opened.pop();
    answer(Failure::none, upgradeFrom(otherServerId, nx::vms::api::protocolVersion()));
    EXPECT_EQ(otherServerId, m_found.pop());
    EXPECT_TRUE(m_errors.isEmpty());
}

TEST_F(ClientMessageBusTest, new_credentials_are_sent_to_the_server)
{
    connect();
    answer(Failure::none, upgradeFrom(m_serverId, nx::vms::api::protocolVersion()));
    m_found.pop();

    const nx::network::http::Credentials credentials(
        nx::network::http::BearerAuthToken("token-2"));
    m_bus->updateOutgoingConnection(m_serverId, credentials);

    const auto message = m_log->sent.pop().toByteArray();
    EXPECT_TRUE(message.contains("token-2")) << message.toStdString();
}

TEST_F(ClientMessageBusTest, credentials_updated_during_the_handshake_are_sent_once_connected)
{
    connect();

    const nx::network::http::Credentials credentials(
        nx::network::http::BearerAuthToken("token-2"));
    m_bus->updateOutgoingConnection(m_serverId, credentials);

    answer(Failure::none, upgradeFrom(m_serverId, nx::vms::api::protocolVersion()));
    m_found.pop();

    const auto message = m_log->sent.pop().toByteArray();
    EXPECT_TRUE(message.contains("token-2")) << message.toStdString();
}

TEST_F(ClientMessageBusTest, old_server_is_not_sent_credentials)
{
    connect();
    answer(Failure::none, upgradeFrom(m_serverId, /*protoVersion*/ 5000));
    m_found.pop();

    const nx::network::http::Credentials credentials(
        nx::network::http::BearerAuthToken("token-2"));
    m_bus->updateOutgoingConnection(m_serverId, credentials);

    EXPECT_FALSE(popWithin(m_log->sent, 1s));
}

} // namespace nx::p2p::client::test
