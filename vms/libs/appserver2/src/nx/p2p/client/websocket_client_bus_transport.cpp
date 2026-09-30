// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "websocket_client_bus_transport.h"

#include <QtCore/QMetaObject>

#include <nx/network/websocket/websocket_handshake.h>
#include <nx/p2p/p2p_fwd.h>
#include <nx/utils/log/log.h>

namespace nx::p2p::client {

using namespace nx::network;

WebSocketClientBusTransport::WebSocketClientBusTransport(ssl::AdapterFunc adapterFunc):
    m_adapterFunc(std::move(adapterFunc))
{
}

WebSocketClientBusTransport::~WebSocketClientBusTransport()
{
    *m_alive = false;
    m_aio.executeInAioThreadSync(
        [this]()
        {
            m_httpClient.reset();
            m_webSocket.reset();
        });
    m_aio.pleaseStopSync();
}

template<typename Func>
void WebSocketClientBusTransport::deliver(Func func)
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

void WebSocketClientBusTransport::open(Request request, QObject* context, Handlers handlers)
{
    m_context = context;
    m_handlers = std::move(handlers);

    m_aio.post(
        [this, request = std::move(request)]() mutable
        {
            m_request = std::move(request);

            m_httpClient = std::make_unique<http::AsyncClient>(m_adapterFunc);
            m_httpClient->bindToAioThread(m_aio.getAioThread());
            m_httpClient->setSendTimeout(m_request.keepAliveTimeout);
            m_httpClient->setResponseReadTimeout(m_request.keepAliveTimeout);
            m_httpClient->setAuthType(http::AuthType::authDigest);

            auto headers = m_request.headers;
            websocket::addClientHeaders(
                &headers, kP2pProtoName, websocket::CompressionType::perMessageDeflate);
            m_httpClient->addRequestHeaders(headers);
            if (m_request.credentials)
                m_httpClient->setCredentials(*m_request.credentials);

            m_httpClient->doGet(m_request.url, [this]() { onResponse(); });
        });
}

void WebSocketClientBusTransport::onResponse()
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
        deliver([this, failure]() { m_handlers.opened(failure, {}); });
        return;
    }

    Response response;
    response.statusCode = m_httpClient->response()->statusLine.statusCode;
    response.headers = m_httpClient->response()->headers;
    response.body = m_httpClient->fetchMessageBodyBuffer();
    response.upgraded =
        websocket::validateResponse(m_httpClient->request(), *m_httpClient->response())
        == websocket::Error::noError;

    if (response.upgraded)
    {
        auto socket = m_httpClient->takeSocket();
        socket->setNonBlockingMode(true);
        m_webSocket = std::make_unique<websocket::WebSocket>(std::move(socket),
            websocket::Role::client,
            m_request.textFrames ? websocket::FrameType::text : websocket::FrameType::binary,
            websocket::compressionType(response.headers));
        m_webSocket->bindToAioThread(m_aio.getAioThread());
        m_webSocket->setAliveTimeout(m_request.keepAliveTimeout);
        m_webSocket->start();
    }
    m_httpClient.reset();

    deliver([this, response = std::move(response)]() mutable
        { m_handlers.opened(Failure::none, std::move(response)); });

    if (m_webSocket)
        readNext();
}

void WebSocketClientBusTransport::readNext()
{
    m_readBuffer.clear();
    m_webSocket->readSomeAsync(&m_readBuffer,
        [this](SystemError::ErrorCode error, size_t bytesRead)
        {
            if (error != SystemError::noError || bytesRead == 0)
            {
                NX_DEBUG(this,
                    "Connection to %1 closed: %2",
                    m_request.url,
                    SystemError::toString(error));
                closeInAioThread();
                return;
            }

            deliver([this, message = std::exchange(m_readBuffer, {})]() mutable
                { m_handlers.message(std::move(message)); });
            readNext();
        });
}

void WebSocketClientBusTransport::send(nx::Buffer message)
{
    m_aio.post(
        [this, message = std::move(message)]() mutable
        {
            if (!m_webSocket || m_closed)
                return;

            m_sendQueue.push_back(std::move(message));
            if (m_sendQueue.size() == 1)
                sendNext();
        });
}

void WebSocketClientBusTransport::sendNext()
{
    m_webSocket->sendAsync(&m_sendQueue.front(),
        [this](SystemError::ErrorCode error, size_t /*bytesSent*/)
        {
            if (error != SystemError::noError)
            {
                closeInAioThread();
                return;
            }

            m_sendQueue.pop_front();
            if (!m_sendQueue.empty())
                sendNext();
        });
}

void WebSocketClientBusTransport::closeInAioThread()
{
    if (m_closed)
        return;

    m_closed = true;
    // Neither the WebSocket nor the queue is destroyed here: this may be one of the WebSocket's
    // own completion handlers, and a send in flight still reads the front of the queue.
    m_aio.post([this]() { m_webSocket.reset(); });
    deliver([this]() { m_handlers.closed(); });
}

} // namespace nx::p2p::client
