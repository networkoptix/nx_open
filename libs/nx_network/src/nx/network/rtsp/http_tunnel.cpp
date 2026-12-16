// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "http_tunnel.h"

#include <nx/network/base64_encoding_socket.h>
#include <nx/network/buffered_stream_socket.h>
#include <nx/network/http/auth_tools.h>
#include <nx/network/http/http_client.h>
#include <nx/network/http/nonce_cache.h>
#include <nx/network/separate_up_down_channel_delegate.h>
#include <nx/network/url/url_parse_helper.h>
#include <nx/utils/log/log.h>
#include <nx/utils/random.h>
#include <nx/utils/std_string_utils.h>

namespace nx::network::rtsp {

namespace {

constexpr int kSessionCookieLength = 22;

/** RFC 9110 forbids -1 here, so 32767 is used, as the GET/POST tunnel spec says. */
constexpr int kPostContentLength = 32767;

bool isConnectionAccepted(const http::HttpClient& client)
{
    // A timeout before the first send may be a connect timeout.
    if (client.totalRequestsSent() > 0)
        return true;

    const auto error = client.lastSysErrorCode();
    return error != SystemError::timedOut && error != SystemError::connectionRefused
        && error != SystemError::hostUnreachable && error != SystemError::networkUnreachable
        && error != SystemError::hostNotFound;
}

bool isTunnelContentType(std::string_view contentType)
{
    return nx::utils::trim(http::header::ContentType(contentType).value) == kHttpTunnelContentType;
}

bool isTunnelResponse(const http::HttpHeaders& headers)
{
    if (const auto contentType = headers.find(http::header::kContentType);
        contentType != headers.end())
    {
        return isTunnelContentType(contentType->second);
    }

    const auto contentLength = headers.find(http::header::kContentLength);
    return contentLength == headers.end() || nx::utils::trim(contentLength->second) == "0";
}

http::Request makePostRequest(const http::Request& getRequest, const std::string& sessionCookie)
{
    http::Request request;
    request.requestLine.method = http::Method::post;
    request.requestLine.version = http::http_1_1;
    request.requestLine.url = getRequest.requestLine.url;
    for (std::string_view name: {http::header::kHost, http::header::kUserAgent})
    {
        if (const auto it = getRequest.headers.find(name); it != getRequest.headers.end())
            request.headers.emplace(name, it->second);
    }
    request.headers.emplace(http::header::kContentType, kHttpTunnelContentType);
    request.headers.emplace(http::header::kContentLength, std::to_string(kPostContentLength));
    request.headers.emplace(kHttpTunnelSessionCookieHeader, sessionCookie);
    request.headers.emplace(http::header::kPragma, "no-cache");
    request.headers.emplace(http::header::kCacheControl, "no-cache");
    return request;
}

/** A Digest response covers the method, so it is recomputed for the nonce of the GET. */
std::optional<std::string> postAuthorization(const http::Request& getRequest,
    const http::Request& postRequest,
    const SocketAddress& endpoint,
    const http::Credentials& credentials)
{
    const auto getAuthorization =
        http::getHeaderValue(getRequest.headers, http::header::Authorization::NAME);
    if (getAuthorization.empty())
        return std::nullopt;

    http::header::Authorization parsed;
    if (!parsed.parse(getAuthorization) || parsed.authScheme != http::header::AuthScheme::digest)
        return std::string(getAuthorization);

    http::header::WWWAuthenticate challenge(http::header::AuthScheme::digest);
    for (std::string name: {"realm", "nonce", "opaque", "algorithm"})
    {
        if (const auto it = parsed.digest->params.find(name); it != parsed.digest->params.end())
            challenge.params.emplace(std::move(name), it->second);
    }
    if (parsed.digest->params.contains("qop"))
        challenge.params.emplace("qop", "auth");

    const auto nonce = challenge.params.find("nonce");
    if (nonce == challenge.params.end())
    {
        NX_DEBUG(NX_SCOPE_TAG, "%1: No Digest nonce to authorize the POST", endpoint);
        return std::nullopt;
    }

    const int nonceCount = http::NonceCache::instance().getNonceCount(
        endpoint, http::server::Role::resourceServer, nonce->second);
    const auto authorization =
        http::generateDigestAuthorization(postRequest, credentials, challenge, nonceCount);
    if (!authorization)
        return std::nullopt;
    return authorization->serialized().toStdString();
}

std::expected<std::unique_ptr<AbstractStreamSocket>, SystemError::ErrorCode> openPostConnection(
    const SocketAddress& endpoint,
    bool isSecure,
    http::Request request,
    const http::Request& getRequest,
    const http::Credentials& credentials,
    const ssl::AdapterFunc& adapterFunc,
    std::chrono::milliseconds connectTimeout,
    std::chrono::milliseconds ioTimeout)
{
    auto socket = SocketFactory::createStreamSocket(adapterFunc, isSecure);
    const auto failure = []()
    {
        const auto error = SystemError::getLastOSErrorCode();
        return std::unexpected(
            error == SystemError::noError ? SystemError::connectionReset : error);
    };

    // The device never sends over the POST, so Nagle would hold each request for a delayed ACK.
    if (!socket->setSendTimeout(ioTimeout) || !socket->setRecvTimeout(ioTimeout)
        || !socket->connect(endpoint, connectTimeout) || !socket->setNoDelay(true))
    {
        return failure();
    }

    if (auto authorization = postAuthorization(getRequest, request, endpoint, credentials))
    {
        http::insertOrReplaceHeader(&request.headers,
            http::HttpHeader(http::header::Authorization::NAME, std::move(*authorization)));
    }

    const auto serialized = request.serialized();
    for (std::size_t sent = 0; sent < serialized.size();)
    {
        const int result = socket->send(serialized.data() + sent, serialized.size() - sent);
        if (result <= 0)
            return failure();
        sent += (std::size_t) result;
    }
    return socket;
}

} // namespace

std::expected<std::unique_ptr<AbstractStreamSocket>, HttpTunnelError> openHttpTunnel(
    const nx::Url& url,
    const http::Credentials& credentials,
    ssl::AdapterFunc adapterFunc,
    std::chrono::milliseconds connectTimeout,
    std::chrono::milliseconds ioTimeout)
{
    const auto endpoint = url::getEndpoint(url);
    const auto sessionCookie = nx::utils::random::generateName(kSessionCookieLength);

    http::HttpClient getClient(adapterFunc);
    getClient.setCredentials(credentials);
    // The POST gets no response, so it may reuse only the nonce of a challenge to this GET.
    getClient.setDisablePrecalculatedAuthorization(true);
    getClient.setSendTimeout(connectTimeout); //< HttpClient connects within the send timeout.
    getClient.setResponseReadTimeout(ioTimeout);
    getClient.setMessageBodyReadTimeout(ioTimeout);
    // The POST must reach the server that holds the GET.
    getClient.setMaxNumberOfRedirects(0);
    getClient.addAdditionalHeader(http::header::kAccept, std::string(kHttpTunnelContentType));
    getClient.addAdditionalHeader(std::string(kHttpTunnelSessionCookieHeader), sessionCookie);
    getClient.addAdditionalHeader(http::header::kPragma, "no-cache");
    getClient.addAdditionalHeader(http::header::kCacheControl, "no-cache");

    if (!getClient.doGet(url))
    {
        const auto error = getClient.lastSysErrorCode();
        NX_DEBUG(NX_SCOPE_TAG, "%1: GET failed: %2", url, SystemError::toString(error));
        return std::unexpected(isConnectionAccepted(getClient)
                ? HttpTunnelError::connectionLost
                : HttpTunnelError::unreachable);
    }

    if (const auto status = getClient.statusCode(); !http::StatusCode::isSuccessCode(status))
    {
        NX_DEBUG(NX_SCOPE_TAG, "%1: GET rejected: %2", url, http::StatusCode::toString(status));
        const bool isUnauthorized = status == http::StatusCode::unauthorized
            || status == http::StatusCode::proxyAuthenticationRequired;
        return std::unexpected(
            isUnauthorized ? HttpTunnelError::unauthorized : HttpTunnelError::notSupported);
    }

    const auto response = getClient.response(); //< Not null after a success status.
    if (!NX_ASSERT(response))
        return std::unexpected(HttpTunnelError::connectionLost);

    if (!isTunnelResponse(response->headers))
    {
        NX_DEBUG(NX_SCOPE_TAG, "%1: GET response is not a tunnel: %2", url, response->headers);
        return std::unexpected(HttpTunnelError::notSupported);
    }

    // The taken socket has none of the HttpClient timeouts.
    std::unique_ptr<AbstractStreamSocket> getConnection = getClient.takeSocket();
    if (!getConnection || !getConnection->setRecvTimeout(ioTimeout))
        return std::unexpected(HttpTunnelError::connectionLost);

    // RTSP data read together with the GET response.
    if (auto preReadData = getClient.fetchMessageBodyBuffer(); !preReadData.empty())
    {
        NX_VERBOSE(NX_SCOPE_TAG, "%1: %2 bytes already read from GET", url, preReadData.size());
        getConnection = std::make_unique<BufferedStreamSocket>(
            std::move(getConnection), std::move(preReadData));
    }

    auto post = openPostConnection(endpoint,
        url.scheme().toLower() == http::kSecureUrlSchemeName,
        makePostRequest(getClient.request(), sessionCookie),
        getClient.request(),
        credentials,
        adapterFunc,
        connectTimeout,
        ioTimeout);
    if (!post)
    {
        NX_DEBUG(NX_SCOPE_TAG, "%1: POST failed: %2", url, SystemError::toString(post.error()));
        return std::unexpected(HttpTunnelError::connectionLost); //< The GET was accepted.
    }

    NX_DEBUG(NX_SCOPE_TAG, "%1: Tunnel opened", url);
    return std::make_unique<SeparateUpDownChannelDelegate>(std::move(getConnection),
        std::make_unique<Base64EncodingSocket>(std::move(*post)),
        SeparateUpDownChannelDelegate::Purpose::client);
}

} // namespace nx::network::rtsp
