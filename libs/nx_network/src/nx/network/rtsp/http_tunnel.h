// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <expected>
#include <memory>
#include <string_view>

#include <nx/network/abstract_socket.h>
#include <nx/network/http/auth_tools.h>
#include <nx/network/socket_factory.h>
#include <nx/utils/url.h>

namespace nx::network::rtsp {

inline constexpr std::string_view kHttpTunnelContentType = "application/x-rtsp-tunnelled";

/** Pairs the GET and the POST of a tunnel. */
inline constexpr std::string_view kHttpTunnelSessionCookieHeader = "x-sessioncookie";

enum class HttpTunnelError
{
    unreachable,
    connectionLost,
    unauthorized,
    notSupported,
};

/**
 * Opens an RTSP over HTTP(S) GET/POST tunnel, required by ONVIF for RTP/RTSP/HTTPS/TCP: the GET
 * receives RTSP responses and media, the POST sends base64-encoded RTSP requests.
 * See [Apple. Tunneling QuickTime RTSP and RTP over HTTP].
 * @return Blocking socket. Each send() is encoded on its own, so it must carry whole RTSP
 *     messages, with an rtsp:// Request-URI.
 */
NX_NETWORK_API std::expected<std::unique_ptr<AbstractStreamSocket>, HttpTunnelError>
    openHttpTunnel(const nx::Url& url,
        const http::Credentials& credentials,
        ssl::AdapterFunc adapterFunc,
        std::chrono::milliseconds connectTimeout,
        std::chrono::milliseconds ioTimeout);

} // namespace nx::network::rtsp
