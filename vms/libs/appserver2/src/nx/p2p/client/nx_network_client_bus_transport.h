// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <deque>
#include <memory>

#include <QtCore/QPointer>

#include <nx/network/aio/basic_pollable.h>
#include <nx/network/http/http_async_client.h>
#include <nx/p2p/transport/i_p2p_transport.h>

#include "client_bus_transport.h"

namespace nx::p2p::client {

/**
 * ClientBusTransport over nx_network's own HTTP client, so it reaches every address nx_network
 * does, cloud-connected Sites included.
 *
 * After the handshake it carries messages the way nx::p2p::MessageBus does, on the same
 * transports: P2PWebsocketTransport when the Server upgrades, P2PHttpClientTransport's
 * long-polling HTTP when it does not.
 *
 * The I/O runs in one AIO thread; results are handed over to the context object's thread.
 */
class NxNetworkClientBusTransport: public ClientBusTransport
{
public:
    explicit NxNetworkClientBusTransport(nx::network::ssl::AdapterFunc adapterFunc);
    virtual ~NxNetworkClientBusTransport() override;

    virtual void open(Request request, QObject* context, Handlers handlers) override;
    virtual void send(nx::Buffer message) override;

private:
    void onHandshakeResponse();
    void readNext();
    void sendNext();
    void closeInAioThread(SystemError::ErrorCode error);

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
    std::unique_ptr<nx::network::http::AsyncClient> m_httpClient; //< The handshake.
    P2pTransportPtr m_transport;
    bool m_opened = false;
    bool m_closed = false;
    std::deque<nx::Buffer> m_sendQueue;
    nx::Buffer m_readBuffer;
};

} // namespace nx::p2p::client
