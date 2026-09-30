// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <deque>
#include <memory>

#include <QtCore/QPointer>

#include <nx/network/aio/basic_pollable.h>
#include <nx/network/http/http_async_client.h>
#include <nx/network/websocket/websocket.h>

#include "client_bus_transport.h"

namespace nx::p2p::client {

/**
 * ClientBusTransport over nx_network's own HTTP client and WebSocket, so it reaches every address
 * nx_network does, cloud-connected Sites included. The I/O runs in one AIO thread; results
 * are handed over to the context object's thread.
 */
class WebSocketClientBusTransport: public ClientBusTransport
{
public:
    explicit WebSocketClientBusTransport(nx::network::ssl::AdapterFunc adapterFunc);
    virtual ~WebSocketClientBusTransport() override;

    virtual void open(Request request, QObject* context, Handlers handlers) override;
    virtual void send(nx::Buffer message) override;

private:
    void onResponse();
    void readNext();
    void sendNext();
    void closeInAioThread();

    /** Runs func on the context object's thread, unless this transport is gone by then. */
    template<typename Func>
    void deliver(Func func);

private:
    nx::network::aio::BasicPollable m_aio;
    nx::network::ssl::AdapterFunc m_adapterFunc;
    std::shared_ptr<std::atomic<bool>> m_alive = std::make_shared<std::atomic<bool>>(true);

    // Owned by the context object's thread.
    QPointer<QObject> m_context;
    Handlers m_handlers;

    // Owned by the AIO thread.
    Request m_request;
    std::unique_ptr<nx::network::http::AsyncClient> m_httpClient;
    std::unique_ptr<nx::network::websocket::WebSocket> m_webSocket;
    nx::Buffer m_readBuffer;
    std::deque<nx::Buffer> m_sendQueue;
    bool m_closed = false;
};

} // namespace nx::p2p::client
