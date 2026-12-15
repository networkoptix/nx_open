// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <string>
#include <string_view>

#include <nx/utils/url.h>

namespace nx::vms::api {

using StreamingProtocol = std::string;

namespace streaming_protocol {

/** RTSP over a plain TCP connection. */
inline const StreamingProtocol kRtsp = "rtsp";

/** RTSP over a TLS connection. */
inline const StreamingProtocol kRtsps = "rtsps";

/**
 * RTSP tunnelled through HTTPS (RTP/RTSP/HTTPS/TCP in the ONVIF Streaming Spec): RTSP requests
 * go in a POST connection, responses and interleaved media come in a GET connection.
 */
inline const StreamingProtocol kRtspOverHttps = "rtsp-over-https";

/** Whether the protocol protects the media stream from eavesdropping. */
inline bool isSecure(const StreamingProtocol& protocol)
{
    return protocol == kRtsps || protocol == kRtspOverHttps;
}

/** Whether a stream URL with the scheme (case-insensitive) can be opened with the protocol. */
NX_VMS_API bool isUrlSchemeOf(const StreamingProtocol& protocol, std::string_view scheme);

/** Whether the stream URL is opened with a secure protocol. */
NX_VMS_API bool isSecureUrl(const nx::Url& url);

} // namespace streaming_protocol

} // namespace nx::vms::api
