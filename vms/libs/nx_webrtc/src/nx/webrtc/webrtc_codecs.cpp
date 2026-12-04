// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "webrtc_codecs.h"

#include <algorithm>
#include <span>

#include "nx_webrtc_ini.h"

namespace nx::webrtc {

namespace {

struct CodecPayloadType
{
    AVCodecID codecId;
    int payloadType;
};

// The codecs sent as they are, with their payload types, most preferred first: that is the order
// of the m-line, and the first one is what a track starts with. 97 and 98 are taken by
// QnUniversalRtpEncoder; G.711 and G.722 keep their static ones (RFC 3551). No VP9: the RTP
// encoder does not packetize it.
constexpr CodecPayloadType kVideoPayloadTypes[] = {
    // H.264 first: every WebRTC endpoint decodes it (RFC 7742), mostly in hardware. VP8, which
    // they all decode too, is the last resort.
    {AV_CODEC_ID_H264, 96},
    {AV_CODEC_ID_H265, 100},
    {AV_CODEC_ID_AV1, 103},
    {AV_CODEC_ID_VP8, 101},
};

constexpr CodecPayloadType kAudioPayloadTypes[] = {
    // G.711 is what every WebRTC endpoint decodes (RFC 7874), and PCMU is what audio is
    // transcoded into.
    {AV_CODEC_ID_PCM_MULAW, 0},
    {AV_CODEC_ID_PCM_ALAW, 8},
    {AV_CODEC_ID_ADPCM_G722, 9},
    {AV_CODEC_ID_OPUS, 111},
};

std::span<const CodecPayloadType> payloadTypesOf(AVMediaType mediaType)
{
    switch (mediaType)
    {
        case AVMEDIA_TYPE_VIDEO:
            return kVideoPayloadTypes;
        case AVMEDIA_TYPE_AUDIO:
            return kAudioPayloadTypes;
        default:
            return {};
    }
}

std::optional<int> payloadTypeOf(AVMediaType mediaType, AVCodecID codecId)
{
    const auto codecs = payloadTypesOf(mediaType);
    const auto it = std::ranges::find(codecs, codecId, &CodecPayloadType::codecId);
    if (it == codecs.end())
        return std::nullopt;
    return it->payloadType;
}

AVMediaType mediaTypeOf(nx::webrtc::TrackType trackType)
{
    return trackType == nx::webrtc::TrackType::audio ? AVMEDIA_TYPE_AUDIO : AVMEDIA_TYPE_VIDEO;
}

bool isSupported(AVMediaType mediaType, AVCodecID codecId)
{
    if (codecId == AV_CODEC_ID_H265 && !::ini().webrtcSrtpTransportEnableH265)
        return false;
    return payloadTypeOf(mediaType, codecId).has_value();
}

// The rtpmap and fmtp lines of `codecId`; empty for a codec that is not offered.
std::vector<std::string> offeredCodecSdp(AVCodecID codecId, int payloadType)
{
    const std::string pt = std::to_string(payloadType);
    switch (codecId)
    {
        case AV_CODEC_ID_H264:
        {
            // Parameter sets go in-band. The level may differ from the offer (RFC 6184), the
            // profile may not, hence the ini parameter.
            std::string fmtp = "a=fmtp:" + pt + " packetization-mode=1;level-asymmetry-allowed=1";
            const std::string profileLevelId = ::ini().webrtcH264ProfileLevelId;
            if (!profileLevelId.empty())
                fmtp += ";profile-level-id=" + profileLevelId;
            return {"a=rtpmap:" + pt + " H264/90000", fmtp};
        }
        case AV_CODEC_ID_VP8:
            return {"a=rtpmap:" + pt + " VP8/90000"};
        case AV_CODEC_ID_H265:
            // RFC 7798 defaults; parameter sets go in-band.
            return {"a=rtpmap:" + pt + " H265/90000"};
        case AV_CODEC_ID_AV1:
            // Payload format defaults; the sequence header goes in-band.
            return {"a=rtpmap:" + pt + " AV1/90000"};
        // 8000 even for G.722, see RFC 3551 section 4.5.2.
        case AV_CODEC_ID_PCM_MULAW:
            return {"a=rtpmap:" + pt + " PCMU/8000"};
        case AV_CODEC_ID_PCM_ALAW:
            return {"a=rtpmap:" + pt + " PCMA/8000"};
        case AV_CODEC_ID_ADPCM_G722:
            return {"a=rtpmap:" + pt + " G722/8000"};
        // Always 48000/2 (RFC 7587). Receivers follow the clock rate change by payload type.
        case AV_CODEC_ID_OPUS:
            return {"a=rtpmap:" + pt + " opus/48000/2"};
        default:
            return {};
    }
}

} // namespace

std::optional<int> rtpPayloadType(AVCodecID codecId)
{
    for (const auto mediaType: {AVMEDIA_TYPE_VIDEO, AVMEDIA_TYPE_AUDIO})
    {
        if (isSupported(mediaType, codecId))
            return payloadTypeOf(mediaType, codecId);
    }
    return std::nullopt;
}

bool isCodecSupported(TrackType trackType, AVCodecID codecId)
{
    return isSupported(mediaTypeOf(trackType), codecId);
}

std::set<AVCodecID> supportedCodecs(TrackType trackType)
{
    const auto mediaType = mediaTypeOf(trackType);
    std::set<AVCodecID> result;
    for (const auto& [codecId, _]: payloadTypesOf(mediaType))
    {
        if (isSupported(mediaType, codecId))
            result.insert(codecId);
    }
    return result;
}

std::vector<int> offeredPayloadTypes(TrackType trackType)
{
    const auto mediaType = mediaTypeOf(trackType);
    std::vector<int> result;
    for (const auto& [codecId, payloadType]: payloadTypesOf(mediaType))
    {
        if (isSupported(mediaType, codecId))
            result.push_back(payloadType);
    }
    return result;
}

std::string offeredMediaSdp(TrackType trackType, uint16_t port)
{
    const auto mediaType = mediaTypeOf(trackType);
    std::string formats;
    std::string attributes;
    std::string feedback;
    for (const auto& [codecId, payloadType]: payloadTypesOf(mediaType))
    {
        if (!isSupported(mediaType, codecId))
            continue;

        formats += " " + std::to_string(payloadType);
        for (const auto& line: offeredCodecSdp(codecId, payloadType))
            attributes += line + "\r\n";

        // Generic NACK (RFC 4585) for every codec: any of them may be streamed.
        feedback += "a=rtcp-fb:" + std::to_string(payloadType) + " nack\r\n";
    }

    return "m=" + std::string(mediaType == AVMEDIA_TYPE_VIDEO ? "video " : "audio ")
        + std::to_string(port) + " UDP/TLS/RTP/SAVPF" + formats + "\r\n" + attributes + feedback;
}

} // namespace nx::webrtc
