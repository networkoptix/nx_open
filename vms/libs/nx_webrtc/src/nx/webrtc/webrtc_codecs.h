// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "webrtc_tracks.h"

// The codecs a sending session delivers as they are; a Device transcodes the rest.
namespace nx::webrtc {

// The payload type of a codec, unique across the BUNDLE group, or nullopt for a codec that is
// not delivered as it is.
NX_WEBRTC_API std::optional<int> rtpPayloadType(AVCodecID codecId);

// Whether `codecId` is delivered as it is on an m-line of `trackType`.
NX_WEBRTC_API bool isCodecSupported(TrackType trackType, AVCodecID codecId);

// The codecs delivered as they are on an m-line of `trackType`.
NX_WEBRTC_API std::set<AVCodecID> supportedCodecs(TrackType trackType);

// The payload types an m-line of `trackType` offers, most preferred first.
NX_WEBRTC_API std::vector<int> offeredPayloadTypes(TrackType trackType);

// The m= line of `trackType` with the rtpmap, fmtp and rtcp-fb lines of its codecs.
NX_WEBRTC_API std::string offeredMediaSdp(TrackType trackType, uint16_t port);

} // namespace nx::webrtc
