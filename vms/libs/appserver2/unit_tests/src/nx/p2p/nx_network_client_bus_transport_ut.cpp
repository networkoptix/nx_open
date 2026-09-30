// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <future>

#include <gtest/gtest.h>

#include <QtCore/QThread>

#include <nx/network/http/custom_headers.h>
#include <nx/network/http/multipart_msg_body_source.h>
#include <nx/network/http/test_http_server.h>
#include <nx/network/url/url_builder.h>
#include <nx/p2p/client/nx_network_client_bus_transport.h>
#include <nx/p2p/p2p_connection_base.h>
#include <nx/p2p/transport/ping_headers.h>
#include <nx/utils/test_support/sync_queue.h>

namespace nx::p2p::client::test {

using namespace std::chrono;
using namespace nx::network;
using Failure = ClientBusTransport::Failure;

/**
 * A Server's transaction bus in long-polling HTTP mode, the way a Site with WebSocket turned
 * off serves it: a handshake, a multipart stream of base64 messages, and a POST per message.
 */
class NxNetworkClientBusTransportHttpMode: public ::testing::Test
{
protected:
    virtual void SetUp() override
    {
        m_server.registerRequestProcessorFunc(
            ConnectionBase::kHttpHandshakeUrlPath,
            [this](http::RequestContext context, http::RequestProcessedHandler handler)
            {
                m_handshakes.push(context.request.headers);
                http::RequestResult result(m_handshakeStatus);
                result.headers.emplace(Qn::EC2_PING_ENABLED_HEADER_NAME, "true");
                handler(std::move(result));
            },
            http::Method::get);

        m_server.registerRequestProcessorFunc(ConnectionBase::kHttpDataUrlPath,
            [this](http::RequestContext context, http::RequestProcessedHandler handler)
            {
                if (context.request.requestLine.method == http::Method::post)
                {
                    m_posts.push(context.request);
                    handler(http::StatusCode::ok);
                    return;
                }

                auto body = std::make_unique<http::MultipartMessageBodySource>("boundary");
                m_stream.set_value(body.get());
                http::RequestResult result(http::StatusCode::ok);
                result.body = std::move(body);
                handler(std::move(result));
            });

        ASSERT_TRUE(m_server.bindAndListen());

        m_contextThread.start();
        m_context.moveToThread(&m_contextThread);
    }

    virtual void TearDown() override
    {
        QMetaObject::invokeMethod(
            &m_context, [this]() { m_transport.reset(); }, Qt::BlockingQueuedConnection);
        m_contextThread.quit();
        m_contextThread.wait();
    }

    void open()
    {
        ClientBusTransport::Request request;
        request.url =
            nx::network::url::Builder()
                .setScheme(http::kUrlSchemeName)
                .setEndpoint(m_server.serverAddress())
                .setPath(ConnectionBase::kHttpHandshakeUrlPath)
                .toUrl();
        request.headers.emplace("X-Test-Identity", "client-1");
        request.textFrames = false;
        request.keepAliveTimeout = 10s;

        m_transport = std::make_unique<NxNetworkClientBusTransport>(ssl::kAcceptAnyCertificate);
        m_transport->open(std::move(request),
            &m_context,
            {
                .opened = [this](Failure failure, ClientBusTransport::Response response)
                { m_opened.push({failure, std::move(response)}); },
                .message = [this](nx::Buffer message) { m_messages.push(std::move(message)); },
                .closed = [this]() { m_closed.push(true); },
            });
    }

    http::MultipartMessageBodySource* stream()
    {
        if (!m_streamBody)
            m_streamBody = m_streamFuture.get();
        return m_streamBody;
    }

    void serverSends(const nx::Buffer& message, http::HttpHeaders headers = {})
    {
        auto body = stream();
        body->post(
            [body, message, headers = std::move(headers)]()
            {
                // With a length, as the Server writes them: a part is complete on arrival.
                body->serializer()->writeBodyPart(
                    "application/ubjson", headers, nx::utils::toBase64(message));
            });
    }

    void serverEndsStream()
    {
        auto body = stream();
        body->post([body]() { body->serializer()->writeEpilogue(); });
    }

protected:
    http::TestHttpServer m_server;
    http::StatusCode::Value m_handshakeStatus = http::StatusCode::ok;
    std::promise<http::MultipartMessageBodySource*> m_stream;
    std::future<http::MultipartMessageBodySource*> m_streamFuture = m_stream.get_future();
    http::MultipartMessageBodySource* m_streamBody = nullptr;

    QThread m_contextThread;
    QObject m_context;
    std::unique_ptr<NxNetworkClientBusTransport> m_transport;

    nx::utils::TestSyncQueue<http::HttpHeaders> m_handshakes;
    nx::utils::TestSyncQueue<http::Request> m_posts;
    nx::utils::TestSyncQueue<std::pair<Failure, ClientBusTransport::Response>> m_opened;
    nx::utils::TestSyncQueue<nx::Buffer> m_messages;
    nx::utils::TestSyncQueue<bool> m_closed;
};

TEST_F(NxNetworkClientBusTransportHttpMode, stream_carries_messages_and_skips_pings)
{
    open();

    const auto handshake = m_handshakes.pop();
    EXPECT_EQ("client-1", http::getHeaderValue(handshake, "X-Test-Identity"));
    EXPECT_FALSE(handshake.contains("Sec-WebSocket-Key"));

    const auto [failure, response] = m_opened.pop();
    EXPECT_EQ(Failure::none, failure);
    EXPECT_EQ(http::StatusCode::ok, response.statusCode);
    EXPECT_TRUE(response.connected);

    serverSends("first");
    serverSends("", {{kPingHeaderName, "ping"}});
    serverSends("second");

    EXPECT_EQ("first", m_messages.pop());
    EXPECT_EQ("second", m_messages.pop());
}

TEST_F(NxNetworkClientBusTransportHttpMode, messages_are_posted_as_base64)
{
    open();
    m_opened.pop();

    m_transport->send("to the server");

    const auto post = m_posts.pop();
    EXPECT_EQ(nx::utils::toBase64(nx::Buffer("to the server")), post.messageBody);
    EXPECT_EQ("client-1", http::getHeaderValue(post.headers, "X-Test-Identity"));
    EXPECT_FALSE(post.headers.contains(kPingHeaderName));
}

TEST_F(NxNetworkClientBusTransportHttpMode, end_of_stream_closes_the_connection)
{
    open();
    m_opened.pop();

    serverSends("last");
    EXPECT_EQ("last", m_messages.pop());

    serverEndsStream();
    m_closed.pop();
}

TEST_F(NxNetworkClientBusTransportHttpMode, unauthorized_handshake_opens_no_stream)
{
    m_handshakeStatus = http::StatusCode::unauthorized;
    open();

    const auto [failure, response] = m_opened.pop();
    EXPECT_EQ(Failure::none, failure);
    EXPECT_EQ(http::StatusCode::unauthorized, response.statusCode);
    EXPECT_FALSE(response.connected);
    EXPECT_EQ(std::future_status::timeout, m_streamFuture.wait_for(500ms));
}

// The Server's answer when a proxy has mangled the upgrade request; it goes on in HTTP mode.
TEST_F(NxNetworkClientBusTransportHttpMode, bad_request_handshake_still_opens_the_stream)
{
    m_handshakeStatus = http::StatusCode::badRequest;
    open();

    const auto [failure, response] = m_opened.pop();
    EXPECT_EQ(Failure::none, failure);
    EXPECT_EQ(http::StatusCode::badRequest, response.statusCode);
    EXPECT_TRUE(response.connected);

    serverSends("first");
    EXPECT_EQ("first", m_messages.pop());
}

} // namespace nx::p2p::client::test
