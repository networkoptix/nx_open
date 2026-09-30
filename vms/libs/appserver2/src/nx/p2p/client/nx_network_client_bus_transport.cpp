// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "nx_network_client_bus_transport.h"

#include <chrono>

#include <QtCore/QMetaObject>

#include <nx/network/http/custom_headers.h>
#include <nx/network/websocket/websocket_handshake.h>
#include <nx/p2p/p2p_connection_base.h>
#include <nx/p2p/p2p_fwd.h>
#include <nx/p2p/transport/p2p_http_client_transport.h>
#include <nx/p2p/transport/p2p_websocket_transport.h>
#include <nx/utils/log/log.h>

namespace nx::p2p::client {

using namespace nx::network;

namespace {

bool isWebSocketHandshake(const nx::Url& url)
{
    return url.path().contains(ConnectionBase::kWebsocketUrlPath);
}

nx::Url dataUrl(nx::Url url)
{
    auto path = url.path();
    path.replace(ConnectionBase::kHttpHandshakeUrlPath, ConnectionBase::kHttpDataUrlPath);
    path.replace(ConnectionBase::kWebsocketUrlPath, ConnectionBase::kHttpDataUrlPath);
    url.setPath(path);
    return url;
}

} // namespace

NxNetworkClientBusTransport::NxNetworkClientBusTransport(ssl::AdapterFunc adapterFunc):
    m_adapterFunc(std::move(adapterFunc))
{
}

NxNetworkClientBusTransport::~NxNetworkClientBusTransport()
{
    *m_alive = false;
    m_aio.executeInAioThreadSync(
        [this]()
        {
            m_httpClient.reset();
            m_transport.reset();
        });
    m_aio.pleaseStopSync();
}

template<typename Func>
void NxNetworkClientBusTransport::deliver(Func func)
{
    if (!m_context)
        return;

    QMetaObject::invokeMethod(
        m_context,
        [alive = m_alive, func = std::move(func)]() mutable
        {
            if (*alive)
                func();
        },
        Qt::QueuedConnection);
}

void NxNetworkClientBusTransport::open(Request request, QObject* context, Handlers handlers)
{
    m_context = context;
    m_handlers = std::move(handlers);

    m_aio.post(
        [this, request = std::move(request)]() mutable
        {
            m_request = std::move(request);

            m_httpClient = std::make_unique<http::AsyncClient>(m_adapterFunc);
            m_httpClient->bindToAioThread(m_aio.getAioThread());
            m_httpClient->setAuthType(http::AuthType::authDigest);
            if (m_request.credentials)
                m_httpClient->setCredentials(*m_request.credentials);
            m_httpClient->setSendTimeout(m_request.keepAliveTimeout);
            m_httpClient->setResponseReadTimeout(m_request.keepAliveTimeout);

            auto headers = m_request.headers;
            if (isWebSocketHandshake(m_request.url))
            {
                websocket::addClientHeaders(
                    &headers, kP2pProtoName, websocket::CompressionType::perMessageDeflate);
            }
            m_httpClient->addRequestHeaders(headers);

            m_httpClient->doGet(m_request.url, [this]() { onHandshakeResponse(); });
        });
}

void NxNetworkClientBusTransport::onHandshakeResponse()
{
    if (m_httpClient->failed())
    {
        const auto failure = m_httpClient->lastSysErrorCode() == SystemError::sslHandshakeError
            ? Failure::tls
            : Failure::connection;
        NX_DEBUG(this,
            "Request to %1 failed: %2",
            m_request.url,
            SystemError::toString(m_httpClient->lastSysErrorCode()));
        m_httpClient.reset();
        m_opened = true;
        deliver([this, failure]() { m_handlers.opened(failure, {}); });
        return;
    }

    Response response;
    response.statusCode = m_httpClient->response()->statusLine.statusCode;
    response.headers = m_httpClient->response()->headers;
    response.body = m_httpClient->fetchMessageBodyBuffer();

    // The bus answers these itself; nx::p2p::MessageBus does not fall back to HTTP for them.
    if (response.statusCode == http::StatusCode::unauthorized
        || response.statusCode == http::StatusCode::forbidden)
    {
        m_httpClient.reset();
        m_opened = true;
        deliver([this, response = std::move(response)]() mutable
            { m_handlers.opened(Failure::none, std::move(response)); });
        return;
    }

    // The same choice of transport, made the same way, as ConnectionBase::onHttpClientDone().
    const bool upgraded = isWebSocketHandshake(m_request.url)
        && websocket::validateResponse(m_httpClient->request(), *m_httpClient->response())
            == websocket::Error::noError;
    if (upgraded)
    {
        auto socket = m_httpClient->takeSocket();
        m_httpClient.reset();
        socket->setNonBlockingMode(true);
        m_transport = std::make_unique<P2PWebsocketTransport>(std::move(socket),
            websocket::Role::client,
            m_request.textFrames ? websocket::FrameType::text : websocket::FrameType::binary,
            websocket::compressionType(response.headers),
            m_request.keepAliveTimeout);
    }
    else
    {
        NX_DEBUG(this,
            "%1 answered %2 without a WebSocket upgrade; using long-polling HTTP",
            m_request.url,
            response.statusCode);
        const bool pingEnabled =
            http::getHeaderValue(response.headers, Qn::EC2_PING_ENABLED_HEADER_NAME) == "true";
        m_transport = std::make_unique<P2PHttpClientTransport>(std::move(m_httpClient),
            m_request.headers,
            websocket::FrameType::binary,
            dataUrl(m_request.url),
            pingEnabled ? std::optional<std::chrono::milliseconds>(ConnectionBase::kPingTimeout)
                        : std::nullopt);
    }
    m_transport->bindToAioThread(m_aio.getAioThread());

    m_transport->start(
        [this, response = std::move(response)](SystemError::ErrorCode error) mutable
        {
            if (m_closed)
                return;

            if (error != SystemError::noError)
            {
                NX_DEBUG(this,
                    "Connection to %1 failed: %2",
                    m_request.url,
                    m_transport->lastErrorMessage());
                closeInAioThread(error);
                return;
            }

            response.connected = true;
            m_opened = true;
            deliver([this, response = std::move(response)]() mutable
                { m_handlers.opened(Failure::none, std::move(response)); });
            readNext();
        });
}

void NxNetworkClientBusTransport::readNext()
{
    m_readBuffer.clear();
    m_transport->readSomeAsync(&m_readBuffer,
        [this](SystemError::ErrorCode error, size_t bytesRead)
        {
            if (m_closed)
                return;

            if (error != SystemError::noError || bytesRead == 0)
            {
                NX_DEBUG(this,
                    "Connection to %1 closed: %2",
                    m_request.url,
                    m_transport->lastErrorMessage());
                closeInAioThread(error);
                return;
            }

            deliver([this, message = std::exchange(m_readBuffer, {})]() mutable
                { m_handlers.message(std::move(message)); });
            readNext();
        });
}

void NxNetworkClientBusTransport::send(nx::Buffer message)
{
    m_aio.post(
        [this, message = std::move(message)]() mutable
        {
            if (m_closed || !m_opened || !m_transport)
                return;

            m_sendQueue.push_back(std::move(message));
            if (m_sendQueue.size() == 1)
                sendNext();
        });
}

void NxNetworkClientBusTransport::sendNext()
{
    m_transport->sendAsync(&m_sendQueue.front(),
        [this](SystemError::ErrorCode error, size_t /*bytesSent*/)
        {
            if (m_closed)
                return;

            if (error != SystemError::noError)
            {
                closeInAioThread(error);
                return;
            }

            m_sendQueue.pop_front();
            if (!m_sendQueue.empty())
                sendNext();
        });
}

void NxNetworkClientBusTransport::closeInAioThread(SystemError::ErrorCode error)
{
    if (m_closed)
        return;

    m_closed = true;
    // Nothing is destroyed here: this may be a completion handler of the very transport, and a
    // send in flight still reads the front of the queue. The destructor does it.

    const auto failure =
        error == SystemError::sslHandshakeError ? Failure::tls : Failure::connection;
    if (m_opened)
        deliver([this]() { m_handlers.closed(); });
    else
        deliver([this, failure]() { m_handlers.opened(failure, {}); });
    m_opened = true;
}

} // namespace nx::p2p::client
