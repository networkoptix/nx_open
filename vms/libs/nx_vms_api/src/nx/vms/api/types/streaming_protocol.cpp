// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "streaming_protocol.h"

#include <algorithm>
#include <array>
#include <utility>

#include <nx/network/http/http_types.h>
#include <nx/network/rtsp/rtsp_types.h>
#include <nx/utils/std_string_utils.h>

namespace nx::vms::api::streaming_protocol {

namespace {

/** Schemes of the stream URLs of the known protocols; a protocol may have several of them. */
const auto& urlSchemes()
{
    static const std::array<std::pair<StreamingProtocol, std::string_view>, 3> kUrlSchemes{{
        {kRtsp, nx::network::rtsp::kUrlSchemeName},
        {kRtsps, nx::network::rtsp::kSecureUrlSchemeName},
        {kRtspOverHttps, nx::network::http::kSecureUrlSchemeName},
    }};
    return kUrlSchemes;
}

} // namespace

bool isUrlSchemeOf(const StreamingProtocol& protocol, std::string_view scheme)
{
    return std::ranges::any_of(urlSchemes(),
        [&](const auto& entry)
        { return entry.first == protocol && nx::utils::stricmp(entry.second, scheme) == 0; });
}

bool isSecureUrl(const nx::Url& url)
{
    const auto scheme = url.scheme().toStdString();
    return std::ranges::any_of(urlSchemes(),
        [&](const auto& entry)
        { return isSecure(entry.first) && nx::utils::stricmp(entry.second, scheme) == 0; });
}

} // namespace nx::vms::api::streaming_protocol
