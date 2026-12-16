// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <optional>

#include <nx/network/aio/abstract_async_connector.h>
#include <nx/network/aio/basic_pollable.h>
#include <nx/network/ssl/helpers.h>
#include <nx/reflect/enum_instrument.h>
#include <nx/reflect/instrument.h>

#include "../abstract_http_request_handler.h"
#include "proxy_worker.h"

namespace nx::network::http::server::proxy {

NX_REFLECTION_ENUM_CLASS(SslMode,
    followIncomingConnection,
    enabled,
    disabled
);

// Represents proxy target.
struct NX_NETWORK_API TargetHost
{
    network::SocketAddress target;
    SslMode sslMode = SslMode::followIncomingConnection;

    /**
     * Filled in case a redirect is needed to reach the requested target.
     * If filled then proxy request will complete with a redirect to the specified URL.
     */
    std::optional<nx::Url> redirectLocation;

    TargetHost() = default;
    TargetHost(network::SocketAddress target);
};

NX_REFLECTION_INSTRUMENT(TargetHost, (target)(sslMode)(redirectLocation))

/**
 * Implements HTTP proxy. Every request that is received by this handler is treated as a request
 * to some other server.
 * The endpoint of the target server is detected by a pure virtual call
 * AbstractProxyHandler::detectProxyTarget.
 *
 * Proxying of both finite and infinite request/response bodies is supported. Message bodies can be
 * represented with both identity and chunked encodings.
 *
 * This class detects proxy target, establishes connection to the target through the virtual call
 * AbstractProxyHandler::createTargetConnector and delegates the actual data proxying to the
 * ProxyWorker class.
 *
 * Note: the class instance lives until response from the target server has been received.
 *
 * Note: as of now, connections to the target server are not reused. So, every request uses its own
 * connection. This is subject to change.
 */
class NX_NETWORK_API AbstractProxyHandler:
    public RequestHandlerWithContext
{
public:
    AbstractProxyHandler();

    virtual void processRequest(
        RequestContext requestContext,
        RequestProcessedHandler completionHandler) override;

    void setTargetHostConnectionInactivityTimeout(
        std::optional<std::chrono::milliseconds> timeout);

    void setSslHandshakeTimeout(
        std::optional<std::chrono::milliseconds> timeout);

    void setCertificateChainVerificationCallback(ssl::VerifyCertificateAsyncFunc cb);

protected:
    using ProxyTargetDetectedHandler = nx::MoveOnlyFunc<void(
        StatusCode::Value resultCode,
        TargetHost proxyTarget)>;

    /**
     * @param request The implementation is allowed to modify this request.
     * NOTE: It is allowed to invoke handler right within this function.
     * There must not be any activity after invoking handler since
     * AbstractProxyHandler can be freed.
     */
    virtual void detectProxyTarget(
        const nx::network::http::ConnectionAttrs& connAttrs,
        const nx::network::SocketAddress& requestSource,
        nx::network::http::Request* const request,
        ProxyTargetDetectedHandler handler) = 0;

    /**
     * By default, a regular socket is created.
     * Override this method to introduce a custom connection logic.
     * E.g., reverse proxy server has to lookup connection in some connection pool.
     */
    virtual std::unique_ptr<aio::AbstractAsyncConnector> createTargetConnector();

private:
    Request m_request;
    std::unique_ptr<AbstractMsgBodySourceWithCache> m_requestBody;
    RequestProcessedHandler m_requestCompletionHandler;
    SocketAddress m_requestSourceEndpoint;
    aio::AbstractAioThread* m_httpConnectionAioThread = nullptr;
    std::unique_ptr<server::proxy::ProxyWorker> m_requestProxyWorker;
    TargetHost m_targetHost;
    bool m_isIncomingConnectionEncrypted = false;
    bool m_sslConnectionRequired = false;
    std::optional<std::chrono::milliseconds> m_targetConnectionInactivityTimeout;
    std::optional<std::chrono::milliseconds> m_sslHandshakeTimeout;
    std::chrono::milliseconds m_connectionSendTimeout = network::kNoTimeout;
    std::unique_ptr<AbstractEncryptedStreamSocket> m_encryptedConnection;
    ssl::VerifyCertificateAsyncFunc m_certificateChainVerificationCallback;

    /**
     * True when the current target connection was taken from ConnectionCache, the process-wide
     * pool of idle keep-alive connections to proxy targets, instead of being newly established.
     */
    bool m_targetConnectionReused = false;

    /**
     * A copy of the request kept so it can be sent once more on a new connection. It is set
     * only for a request that is safe to repeat (see isRetryableOnNewConnection) and that is
     * going over a reused connection. A reused connection may have been closed by the target
     * just before the request was sent; that race is the only failure that is retried.
     */
    std::optional<Request> m_requestToRetry;

    void fixRequestHeaders();

    static bool isRetryableOnNewConnection(const Request& request);

    /**
     * @return true if the request has been restarted on a new connection. In that case the
     * result must not be reported to the client.
     */
    bool retryOnNewConnectionIfAppropriate(const RequestResult& requestResult);

    void startProxying(
        StatusCode::Value resultCode,
        TargetHost proxyTarget);

    void onCacheLookupFinished(
        std::unique_ptr<AbstractStreamSocket> socket);

    void onConnected(
        const network::SocketAddress& targetAddress,
        SystemError::ErrorCode errorCode,
        std::unique_ptr<network::AbstractStreamSocket> connection,
        std::unique_ptr<aio::AbstractAsyncConnector> connector);

    void proxyRequestToTarget(std::unique_ptr<AbstractStreamSocket> connection);

    void sendTargetServerResponse(RequestResult requestResult);

    void removeKeepAliveConnectionHeaders(HttpHeaders* responseHeaders);

    void establishSecureConnectionToTheTarget(
        std::unique_ptr<AbstractStreamSocket> connection);

    void processSslHandshakeResult(SystemError::ErrorCode handshakeResult);

    static void acceptAllCertificates(
        ssl::CertificateChainView, nx::MoveOnlyFunc<void(bool)>);
};

//-------------------------------------------------------------------------------------------------

/**
 * Implements regular HTTP proxy.
 * Host to proxy to is taken from the request URL.
 */
class NX_NETWORK_API ProxyHandler:
    public AbstractProxyHandler
{
protected:
    virtual void detectProxyTarget(
        const ConnectionAttrs& connAttrs,
        const SocketAddress& requestSource,
        Request* const request,
        ProxyTargetDetectedHandler handler) override;
};

} // namespace nx::network::http::server::proxy
