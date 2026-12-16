// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

#include <nx/network/aio/basic_pollable.h>
#include <nx/network/connection_cache.h>
#include <nx/network/connection_server/base_stream_protocol_connection.h>
#include <nx/network/debug/object_instance_counter.h>
#include <nx/network/http/async_channel_message_body_source.h>
#include <nx/network/http/http_types.h>
#include <nx/network/http/server/abstract_http_request_handler.h>
#include <nx/network/http/server/http_stream_socket_server.h>

#include "message_body_converter.h"

namespace nx::network::http::server::proxy {

/**
 * Proxies HTTP request and corresponding response.
 *
 * Note: this class should not be used directly. It is instantiated inside AbstractProxyHandler.
 */
class NX_NETWORK_API ProxyWorker:
    public nx::network::aio::BasicPollable
{
    using base_type = nx::network::aio::BasicPollable;
    using ResponseMsgBodySource = AsyncChannelMessageBodySource<AbstractStreamSocket>;

public:
    using ProxyCompletionHander = nx::MoveOnlyFunc<void(
        RequestResult requestResult)>;

    ProxyWorker(
        network::SocketAddress targetHost,
        const char* originalRequestScheme,
        bool isSslConnectionRequired,
        Request translatedRequest,
        std::unique_ptr<AbstractMsgBodySourceWithCache> requestBody,
        std::unique_ptr<AbstractStreamSocket> connectionToTheTargetPeer);

    void setTargetHostConnectionInactivityTimeout(std::chrono::milliseconds timeout);

    /**
     * MUST be called to start actual activity.
     * @param handler Invoked when there is a response from target server.
     *   Or target server is not responding.
     *   The response may contain message body of unknown size (e.g., video stream).
     */
    void start(ProxyCompletionHander handler);

    virtual void bindToAioThread(nx::network::aio::AbstractAioThread* aioThread) override;

    /**
     * Tells whether the connection to the target closed before the target sent a single byte of
     * response. Valid after the completion handler has been called with a 503 (Service
     * Unavailable) result.
     *
     * Why this matters: a keep-alive connection taken from ConnectionCache may have been closed
     * by the target (for example, its idle timeout fired) just before this worker sent the
     * request on it. In that case the target never saw the request, or at least never started
     * answering it, so an idempotent request (for example GET, HEAD or DELETE) can be safely
     * sent again on another connection. If the target sent even one byte, it has started
     * processing the request, and a retry could repeat its side effects or mix two responses.
     *
     * An inactivity timeout does not count: the target may still be processing the request.
     */
    bool failedBeforeAnyResponseBytes() const;

protected:
    virtual void stopWhileInAioThread() override;

private:
    nx::Url m_proxyHostUrl;
    network::SocketAddress m_targetHost;
    std::string m_targetHostName;
    bool m_isSslConnectionRequired;
    std::unique_ptr<AsyncMessagePipeline> m_targetHostPipeline;
    nx::network::server::CloseHandlerSubscription m_closeSubscription;
    ProxyCompletionHander m_completionHandler;
    std::unique_ptr<AbstractMessageBodyConverter> m_messageBodyConverter;
    nx::Buffer m_messageBodyBuffer;
    Message m_responseMessage;
    const int m_proxyingId;
    static std::atomic<int> m_proxyingIdSequence;
    Request m_translatedRequest;
    std::unique_ptr<AbstractMsgBodySourceWithCache> m_requestBody;
    bool m_requestSent = false;
    /** See failedBeforeAnyResponseBytes(). Set in onConnectionClosed(). */
    bool m_failedBeforeAnyResponseBytes = false;

    /**
     * What is known about how long the target keeps an idle keep-alive connection open. Used
     * to give the connection an idle deadline in ConnectionCache, so it is not reused just as
     * the target closes it.
     */
    struct TargetKeepAlive
    {
        /** The timeout from the target's "Keep-Alive: timeout=N" response header, if any. */
        std::optional<std::chrono::seconds> advertisedTimeout;

        /**
         * Time from the moment the request was fully sent to the moment the response headers
         * arrived. It is the round trip to the target plus the target's processing time, so it
         * never underestimates the round trip.
         */
        std::optional<std::chrono::steady_clock::duration> roundTrip;
    };

    TargetKeepAlive m_targetKeepAlive;
    std::optional<std::chrono::steady_clock::time_point> m_requestSentTime;

    nx::network::debug::ObjectInstanceCounter<ProxyWorker> m_instanceCounter;

    void onConnectionClosed(SystemError::ErrorCode closeReason);

    void replaceTargetHostWithFullCloudNameIfAppropriate(
        const AbstractStreamSocket* connectionToTheTargetPeer);

    void onMessageFromTargetHost(Message message);
    bool messageBodyNeedsConvertion(const Response& response);
    void startMessageBodyStreaming(Message message);
    std::unique_ptr<ResponseMsgBodySource> prepareStreamingMessageBody(const Message& message);

    void onSomeMessageBodyRead(nx::Buffer someMessageBody);
    void onMessageEnd();
    std::unique_ptr<AbstractMsgBodySource> prepareFixedMessageBody();
    void updateMessageHeaders(Response* response);

    void prepareConnectionBridging(RequestResult* requestResult);

    static bool isConnectionShouldBeClosed(const Response& response);

    /**
     * Puts the connection to the target into ConnectionCache, with an idle deadline when the
     * target advertised its keep-alive timeout, or closes it when reusing it would be unsafe.
     * Static because the streaming path calls it after the response has been delivered to the
     * client, when this worker may no longer exist.
     * @param endOfBodyReceivedTime When the last byte of the response arrived from the target.
     * @param bodySize Size of the response body in bytes.
     */
    static void putConnectionToCache(nx::network::ConnectionCache::ConnectionInfo connectionInfo,
        std::unique_ptr<AbstractStreamSocket> connection,
        const TargetKeepAlive& targetKeepAlive,
        std::optional<std::chrono::steady_clock::time_point> endOfBodyReceivedTime,
        std::optional<std::uint64_t> bodySize);
};

} // namespace nx::network::http::server::proxy
