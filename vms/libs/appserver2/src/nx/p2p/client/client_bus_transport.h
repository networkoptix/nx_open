// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

#include <QtCore/QObject>

#include <nx/network/http/auth_tools.h>
#include <nx/network/http/http_types.h>
#include <nx/network/socket_factory.h>
#include <nx/utils/buffer.h>
#include <nx/utils/move_only_func.h>
#include <nx/utils/url.h>

namespace nx::p2p::client {

/**
 * One connection to a Server's transaction bus, as a client needs it: a handshake request that
 * carries the peer's identity, then whole messages in both directions. The request URL's path
 * says whether a WebSocket upgrade is asked for.
 *
 * Every handler is called on the thread of the context object given to open(). Destroyed on
 * that thread, while the context object lives, the transport closes the connection and calls
 * no handler after that.
 */
class ClientBusTransport
{
public:
    enum class Failure
    {
        none,
        /** The connection could not be made or broke before an answer. */
        connection,
        /** The TLS handshake failed: the Server's certificate was not accepted. */
        tls,
    };

    struct Response
    {
        int statusCode = 0;
        nx::network::http::HttpHeaders headers;
        nx::Buffer body;

        /**
         * Messages may follow: the connection was upgraded to WebSocket, or a transport that
         * can do so has opened a long-polling HTTP stream in its place.
         */
        bool connected = false;
    };

    struct Handlers
    {
        /** Called once: with the Server's answer, or with the reason there was none. */
        nx::MoveOnlyFunc<void(Failure failure, Response response)> opened;

        nx::MoveOnlyFunc<void(nx::Buffer message)> message;

        /** An upgraded connection has ended. */
        nx::MoveOnlyFunc<void()> closed;
    };

    struct Request
    {
        nx::Url url;
        nx::network::http::HttpHeaders headers;
        std::optional<nx::network::http::Credentials> credentials;

        /** Messages are text frames (JSON) rather than binary ones (UBJSON). */
        bool textFrames = true;

        /** How long the connection may stay silent before it is considered dead. */
        std::chrono::milliseconds keepAliveTimeout{};
    };

    virtual ~ClientBusTransport() = default;

    virtual void open(Request request, QObject* context, Handlers handlers) = 0;

    /** Queues one message; ignored until `opened` reports the connection as connected. */
    virtual void send(nx::Buffer message) = 0;
};

using ClientBusTransportFactory =
    std::function<std::unique_ptr<ClientBusTransport>(nx::network::ssl::AdapterFunc)>;

} // namespace nx::p2p::client
