// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "proxy_worker.h"

#include <nx/network/cloud/cloud_stream_socket.h>
#include <nx/network/http/buffer_source.h>
#include <nx/network/http/global_context.h>
#include <nx/network/url/url_builder.h>
#include <nx/utils/log/log.h>

namespace nx::network::http::server::proxy {

namespace {

// --- Idle deadline for cached connections to the target.
//
// A target such as the VMS mediaserver closes an idle keep-alive connection a fixed time after
// its last response, and announces that time with "Keep-Alive: timeout=N" (N in seconds). If
// the proxy reuses the connection too close to that moment, its request reaches the target
// after the target has closed the connection, and the request fails without a response.
//
// The mediaserver's timer starts when it finishes writing the response, before the proxy has read
// it. The proxy's request then needs time to travel back. So the proxy stops reusing the
// connection for some margin before the advertised timeout, counted from when it read the last
// byte:
//
//     margin   = min(measured round trip, kMaxRoundTripInMargin) + kSafetyMargin
//     deadline = last response byte read + advertised timeout - margin
//
// The measured round trip includes the target's processing time, so it only errs on the
// safe side (a larger margin). It is capped so a slow request does not stop reuse entirely.

static constexpr std::chrono::milliseconds kMaxRoundTripInMargin = std::chrono::seconds(1);
static constexpr std::chrono::milliseconds kSafetyMargin = std::chrono::milliseconds(500);

// For a large response body, the target's last write completes while much of the body is still
// in socket buffers between the two hosts. The target's idle timer then starts well before the
// proxy reads the last byte, by an amount the proxy cannot measure. Such connections are not
// cached when the target advertised a timeout. 64 KB stays below typical socket buffer sizes.
static constexpr std::uint64_t kMaxBodySizeForIdleDeadline = 64 * 1024;

/**
 * Parses the timeout from a "Keep-Alive" header such as "timeout=5, max=100".
 * @return nullopt when the header is absent, has no timeout, or the timeout is not a positive
 *     number of seconds.
 */
std::optional<std::chrono::seconds> parseKeepAliveTimeout(const HttpHeaders& headers)
{
    const auto it = headers.find("Keep-Alive");
    if (it == headers.end())
        return std::nullopt;

    header::KeepAlive keepAlive;
    if (!keepAlive.parse(it->second) || keepAlive.timeout <= std::chrono::seconds::zero())
        return std::nullopt;

    return keepAlive.timeout;
}

} // namespace

std::atomic<int> ProxyWorker::m_proxyingIdSequence(0);

ProxyWorker::ProxyWorker(
    network::SocketAddress targetHost,
    const char* originalRequestScheme,
    bool isSslConnectionRequired,
    Request translatedRequest,
    std::unique_ptr<AbstractMsgBodySourceWithCache> requestBody,
    std::unique_ptr<AbstractStreamSocket> connectionToTheTargetPeer)
    :
    m_targetHost(std::move(targetHost)),
    m_targetHostName(m_targetHost.toString()),
    m_isSslConnectionRequired(isSslConnectionRequired),
    m_proxyingId(++m_proxyingIdSequence)
{
    replaceTargetHostWithFullCloudNameIfAppropriate(connectionToTheTargetPeer.get());

    NX_VERBOSE(this, "Proxy %1. Starting proxying to %2(%3) (path %4) from %5",
        m_proxyingId, m_targetHostName, connectionToTheTargetPeer->getForeignAddress(),
        translatedRequest.requestLine.url, connectionToTheTargetPeer->getLocalAddress());

    m_targetHostPipeline = std::make_unique<AsyncMessagePipeline>(
        std::move(connectionToTheTargetPeer));
    m_targetHostPipeline->parser().streamReader().setParseHeadersStrict(false);

    m_closeSubscription = m_targetHostPipeline->registerCloseHandler(
        [this](auto closeReason, auto /*connectionDestroyed*/)
        { onConnectionClosed(closeReason); });

    m_targetHostPipeline->setMessageHandler(
        [this](auto&&... args) { onMessageFromTargetHost(std::forward<decltype(args)>(args)...); });
    m_targetHostPipeline->setOnSomeMessageBodyAvailable(
        [this](auto&&... args) { onSomeMessageBodyRead(std::forward<decltype(args)>(args)...); });
    m_targetHostPipeline->setOnMessageEnd(
        [this](auto&&... args) { onMessageEnd(std::forward<decltype(args)>(args)...); });

    m_proxyHostUrl = url::Builder().setScheme(originalRequestScheme)
        .setEndpoint(getHeaderValue(translatedRequest.headers, "Host"));

    bindToAioThread(m_targetHostPipeline->getAioThread());

    m_translatedRequest = std::move(translatedRequest);
    m_requestBody = std::move(requestBody);
}

void ProxyWorker::setTargetHostConnectionInactivityTimeout(
    std::chrono::milliseconds timeout)
{
    m_targetHostPipeline->setInactivityTimeout(timeout);
}

void ProxyWorker::start(ProxyCompletionHander handler)
{
    // Making sure sending & receiving is started atomically.
    post(
        [this, handler = std::move(handler)]() mutable
        {
            m_completionHandler = std::move(handler);

            Message requestMsg(MessageType::request);
            *requestMsg.request = std::move(m_translatedRequest);
            m_targetHostPipeline->sendMessage(
                std::move(requestMsg),
                std::exchange(m_requestBody, nullptr),
                [this](SystemError::ErrorCode resultCode)
                {
                    NX_VERBOSE(this, "Proxy %1. Sending message completed with result %2",
                        m_proxyingId, SystemError::toString(resultCode));
                    m_requestSent = resultCode == SystemError::noError;

                    // Start of the round-trip measurement, see TargetKeepAlive::roundTrip.
                    if (resultCode == SystemError::noError)
                        m_requestSentTime = nx::utils::monotonicTime();
                });

            m_targetHostPipeline->startReadingConnection();
        });
}

void ProxyWorker::bindToAioThread(
    nx::network::aio::AbstractAioThread* aioThread)
{
    base_type::bindToAioThread(aioThread);

    m_targetHostPipeline->bindToAioThread(aioThread);
}

bool ProxyWorker::failedBeforeAnyResponseBytes() const
{
    return m_failedBeforeAnyResponseBytes;
}

void ProxyWorker::onConnectionClosed(SystemError::ErrorCode closeReason)
{
    // totalBytesReceived() counts raw bytes read from the target socket before they are parsed,
    // so 0 means the target has not started a response. For TLS targets the socket is the TLS
    // adapter, so the count is of decrypted application data. The close reason is
    // connectionReset when the target closed the connection gracefully (TCP FIN), or the
    // socket error (for example, a reset or a broken pipe while sending the request).
    // timedOut comes from the inactivity timer and is excluded: the target may have received
    // the request and still be working on it.
    const auto bytesReceived = m_targetHostPipeline->totalBytesReceived();
    m_failedBeforeAnyResponseBytes = bytesReceived == 0 && closeReason != SystemError::timedOut;

    NX_DEBUG(this,
        "Proxy %1. Connection to target peer %2(%3) has been closed: %4. "
        "Response bytes received: %5",
        m_proxyingId,
        m_targetHostName,
        m_targetHostPipeline->socket()->getForeignAddress().toString(),
        SystemError::toString(closeReason),
        bytesReceived);

    nx::swapAndCall(m_completionHandler, StatusCode::serviceUnavailable);
}

void ProxyWorker::stopWhileInAioThread()
{
    base_type::stopWhileInAioThread();

    m_closeSubscription.reset();
    m_targetHostPipeline.reset();
}

void ProxyWorker::replaceTargetHostWithFullCloudNameIfAppropriate(
    const AbstractStreamSocket* connectionToTheTargetPeer)
{
    auto foreignHostFullCloudName = connectionToTheTargetPeer->getForeignHostName();
    if (foreignHostFullCloudName.empty())
        return;
    if (!nx::utils::endsWith(foreignHostFullCloudName, m_targetHostName))
        return; //< We only make address more precise here, not replacing it.

    m_targetHostName = connectionToTheTargetPeer->getForeignHostName();
}

void ProxyWorker::onMessageFromTargetHost(Message message)
{
    if (message.type != MessageType::response)
    {
        NX_DEBUG(this, "Proxy %1. Received unexpected request from target host %2(%3). "
            "Closing connection...", m_proxyingId, m_targetHostName,
            m_targetHostPipeline->socket()->getForeignAddress());

        // TODO: #akolesnikov Use better status code.
        nx::swapAndCall(m_completionHandler, StatusCode::serviceUnavailable);
        return;
    }

    // If the send-completion handler has not run yet, the round trip stays unknown and the
    // most conservative margin is used later.
    if (m_requestSentTime)
        m_targetKeepAlive.roundTrip = nx::utils::monotonicTime() - *m_requestSentTime;
    m_targetKeepAlive.advertisedTimeout = parseKeepAliveTimeout(message.response->headers);

    const auto statusCode = message.response->statusLine.statusCode;
    const auto contentType = getHeaderValue(message.response->headers, "Content-Type");

    NX_VERBOSE(this, "Proxy %1. Received response from target host %2(%3). status %4, Content-Type %5",
        m_proxyingId, m_targetHostName,
        m_targetHostPipeline->socket()->getForeignAddress().toString(),
        StatusCode::toString(statusCode),
        contentType.empty() ? std::string("none") : contentType);

    if (isMessageBodyPresent(*message.response) &&
        !messageBodyNeedsConvertion(*message.response))
    {
        return startMessageBodyStreaming(std::move(message));
    }

    // Will send message with the full body when available.
    m_responseMessage = std::move(message);
}

void ProxyWorker::startMessageBodyStreaming(Message message)
{
    std::unique_ptr<ResponseMsgBodySource> msgBody = prepareStreamingMessageBody(message);
    RequestResult requestResult(
        static_cast<StatusCode::Value>(message.response->statusLine.statusCode),
        std::move(msgBody));
    // A target that answered early (e.g. with a redirect) still waits for the rest of the request.
    if (m_requestSent && !isConnectionShouldBeClosed(*message.response))
    {
        requestResult.connectionEvents.onResponseHasBeenSent =
            [targetHost = m_targetHost,
                isSslConnectionRequired = m_isSslConnectionRequired,
                targetKeepAlive = m_targetKeepAlive](HttpServerConnection* conn)
        {
            auto msgSource = conn->takeCurrentMsgBody();
            if (!msgSource)
                return;
            auto* socketSource = dynamic_cast<ResponseMsgBodySource*>(msgSource.get());
            if (!socketSource)
                return;
            ConnectionCache::ConnectionInfo ci{targetHost, isSslConnectionRequired};
            auto socket = socketSource->takeChannel();
            if (!socket->isConnected())
                return;
            putConnectionToCache(std::move(ci),
                std::move(socket),
                targetKeepAlive,
                socketSource->endOfBodyReceivedTime(),
                socketSource->contentLength());
        };
    }
    requestResult.headers = std::move(message.response->headers);

    nx::swapAndCall(m_completionHandler, std::move(requestResult));
}

std::unique_ptr<ProxyWorker::ResponseMsgBodySource>
    ProxyWorker::prepareStreamingMessageBody(const Message& message)
{
    const auto contentType = getHeaderValue(message.response->headers, "Content-Type");

    NX_VERBOSE(this, "Proxy %1 (target %2). Preparing streaming message body of type %3",
        m_proxyingId, m_targetHostName, contentType);

    auto bodySource = makeAsyncChannelMessageBodySource(
        contentType,
        m_targetHostPipeline->takeSocket());

    const auto contentLengthIter = message.response->headers.find("Content-Length");
    if (contentLengthIter != message.response->headers.end())
        bodySource->setMessageBodyLimit(nx::utils::stoull(contentLengthIter->second));

    m_closeSubscription.reset();
    m_targetHostPipeline.reset();
    return bodySource;
}

bool ProxyWorker::messageBodyNeedsConvertion(const Response& response)
{
    const auto contentTypeIter = response.headers.find("Content-Type");
    if (contentTypeIter == response.headers.end())
        return false;

    m_messageBodyConverter = MessageBodyConverterFactory::instance().create(
        m_proxyHostUrl,
        m_targetHostName,
        contentTypeIter->second);
    if (m_messageBodyConverter)
    {
        NX_VERBOSE(this, "Proxy %1 (target %2). Message body needs conversion",
            m_proxyingId, m_targetHostName);
    }
    return m_messageBodyConverter != nullptr;
}

void ProxyWorker::onSomeMessageBodyRead(nx::Buffer someMessageBody)
{
    m_messageBodyBuffer += someMessageBody;
}

void ProxyWorker::onMessageEnd()
{
    // The whole response has been read from the target at this point. Captured before
    // prepareFixedMessageBody() takes the buffer.
    const auto endOfBodyReceivedTime = nx::utils::monotonicTime();
    const std::uint64_t bodySize = m_messageBodyBuffer.size();

    std::unique_ptr<AbstractMsgBodySource> msgBody;
    if (isMessageBodyPresent(*m_responseMessage.response))
    {
        updateMessageHeaders(m_responseMessage.response);
        msgBody = prepareFixedMessageBody();
    }

    const auto statusCode = m_responseMessage.response->statusLine.statusCode;
    RequestResult requestResult(
        static_cast<StatusCode::Value>(statusCode),
        std::move(msgBody));

    if (statusCode == StatusCode::switchingProtocols)
        prepareConnectionBridging(&requestResult);

    if (m_requestSent && m_targetHostPipeline->socket()
        && !isConnectionShouldBeClosed(*m_responseMessage.response))
    {
        ConnectionCache::ConnectionInfo ci{m_targetHost, m_isSslConnectionRequired};
        auto socket = m_targetHostPipeline->takeSocket();
        if (socket->isConnected())
        {
            putConnectionToCache(std::move(ci),
                std::move(socket),
                m_targetKeepAlive,
                endOfBodyReceivedTime,
                bodySize);
        }
    }

    requestResult.headers = std::exchange(m_responseMessage.response->headers, {});

    nx::swapAndCall(m_completionHandler, std::move(requestResult));
}

std::unique_ptr<AbstractMsgBodySource> ProxyWorker::prepareFixedMessageBody()
{
    NX_VERBOSE(this, "Proxy %1 (target %2). Preparing fixed message body",
        m_proxyingId, m_targetHostName);

    updateMessageHeaders(m_responseMessage.response);

    decltype(m_messageBodyBuffer) messageBodyBuffer;
    m_messageBodyBuffer.swap(messageBodyBuffer);

    const auto contentType = getHeaderValue(
        m_responseMessage.response->headers,
        "Content-Type");

    if (m_messageBodyConverter)
    {
        return std::make_unique<BufferSource>(
            contentType,
            m_messageBodyConverter->convert(std::move(messageBodyBuffer)));
    }
    else
    {
        return std::make_unique<BufferSource>(
            contentType,
            std::move(messageBodyBuffer));
    }
}

void ProxyWorker::updateMessageHeaders(Response* response)
{
    insertOrReplaceHeader(
        &response->headers,
        HttpHeader("Content-Encoding", "identity"));
    response->headers.erase("Transfer-Encoding");
}

void ProxyWorker::prepareConnectionBridging(RequestResult* requestResult)
{
    requestResult->connectionEvents.onResponseHasBeenSent =
        [proxyingId = m_proxyingId, targetHost = m_targetHostName,
            serverConnection = m_targetHostPipeline->takeSocket()](
                HttpServerConnection* clientConnection) mutable
        {
            NX_VERBOSE(typeid(ProxyWorker),
                "Proxy %1 (target %2). Setting up bridge for upgraded connection between %3 and %4",
                proxyingId, targetHost, clientConnection->lastRequestSource(),
                serverConnection->getForeignAddress());

            clientConnection->startConnectionBridging(std::move(serverConnection));
        };
}

bool ProxyWorker::isConnectionShouldBeClosed(const Response& response)
{
    const bool isKeepAlive = response.statusLine.version == http_1_1
        && nx::utils::stricmp(getHeaderValue(response.headers, "Connection"), "close") != 0;
    return !isKeepAlive;
}

void ProxyWorker::putConnectionToCache(nx::network::ConnectionCache::ConnectionInfo connectionInfo,
    std::unique_ptr<AbstractStreamSocket> connection,
    const TargetKeepAlive& targetKeepAlive,
    std::optional<std::chrono::steady_clock::time_point> endOfBodyReceivedTime,
    std::optional<std::uint64_t> bodySize)
{
    using namespace std::chrono;

    auto& connectionCache = SocketGlobals::httpGlobalContext().connectionCache;

    // A target that does not advertise its timeout gets the cache's default expiration.
    if (!targetKeepAlive.advertisedTimeout)
        return connectionCache.put(std::move(connectionInfo), std::move(connection));

    const auto& target = connectionInfo.addr;

    // The connection is dropped (closed by going out of scope) rather than cached whenever the
    // deadline cannot be computed reliably or has already passed.
    if (!endOfBodyReceivedTime || !bodySize || *bodySize > kMaxBodySizeForIdleDeadline)
    {
        NX_VERBOSE(typeid(ProxyWorker),
            "Not caching connection to %1: body size %2 is unknown "
            "or too large to tell when the target's %3 keep-alive timeout started",
            target,
            bodySize,
            *targetKeepAlive.advertisedTimeout);
        return;
    }

    const milliseconds roundTrip = targetKeepAlive.roundTrip
        ? std::min(duration_cast<milliseconds>(*targetKeepAlive.roundTrip), kMaxRoundTripInMargin)
        : kMaxRoundTripInMargin;
    const auto margin = roundTrip + kSafetyMargin;
    const steady_clock::time_point idleDeadline =
        *endOfBodyReceivedTime + *targetKeepAlive.advertisedTimeout - margin;

    if (idleDeadline <= nx::utils::monotonicTime())
    {
        NX_VERBOSE(typeid(ProxyWorker),
            "Not caching connection to %1: the target's %2 "
            "keep-alive timeout minus the %3 margin has already passed",
            target,
            *targetKeepAlive.advertisedTimeout,
            margin);
        return;
    }

    NX_VERBOSE(typeid(ProxyWorker),
        "Caching connection to %1 for %2 (target keep-alive timeout "
        "%3, margin %4)",
        target,
        duration_cast<milliseconds>(idleDeadline - nx::utils::monotonicTime()),
        *targetKeepAlive.advertisedTimeout,
        margin);

    connectionCache.put(std::move(connectionInfo), std::move(connection), idleDeadline);
}

} // namespace nx::network::http::server::proxy
