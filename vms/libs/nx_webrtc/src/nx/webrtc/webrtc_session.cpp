// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "webrtc_session.h"

#include <algorithm>

#include <core/resource/camera_resource.h>
#include <nx/network/socket_global.h>
#include <nx/sdk/helpers/uuid_helper.h>
#include <nx/utils/crypt/linux_passwd_crypt.h>
#include <nx/utils/scope_guard.h>
#include <nx/vms/common/system_context.h>

#include "webrtc_codecs.h"
#include "webrtc_ice_relay.h"
#include "webrtc_ice_tcp.h"
#include "webrtc_ice_udp.h"
#include "webrtc_receiver.h"
#include "webrtc_session_pool.h"
#include "webrtc_srflx.h"
#include "webrtc_streamer.h"
#include "webrtc_tracker.h"

/* RFC list:
 * https://webrtcforthecurious.com/docs/03-connecting/ - Overview of connecting process
 * http://rtcweb-wg.github.io/jsep/ - JavaScript Session Establishment Protocol
 * https://datatracker.ietf.org/doc/html/rfc3264 - An Offer/Answer Model with the Session Description Protocol (SDP)
 * https://datatracker.ietf.org/doc/html/rfc5245 - Interactive Connectivity Establishment (ICE) - old.
 * https://datatracker.ietf.org/doc/html/rfc8445 - Interactive Connectivity Establishment (ICE)
 * https://datatracker.ietf.org/doc/html/rfc6544 - TCP Candidates with Interactive Connectivity Establishment (ICE)
 * https://datatracker.ietf.org/doc/html/rfc4145 - TCP-Based Media Transport in the Session Description Protocol (SDP)
 * https://datatracker.ietf.org/doc/html/rfc4571 - Framing RTP and RTCP over Connection-Oriented Transport
 * https://datatracker.ietf.org/doc/html/rfc8489 - Session Traversal Utilities for NAT (STUN)
 * https://datatracker.ietf.org/doc/html/rfc8656 - Traversal Using Relays around NAT (TURN)
 * https://datatracker.ietf.org/doc/html/rfc5764 - DTLS Extension to Establish Keys for the SRTP
 * https://datatracker.ietf.org/doc/html/rfc3711 - The Secure Real-time Transport Protocol (SRTP)
 * https://datatracker.ietf.org/doc/html/rfc4585 - Extended RTP Profile for RTCP-Based Feedback (RTP/AVPF)
 * */

namespace {

std::string generatePwd(int size)
{
    auto result = nx::crypt::generateSalt(size).toStdString();
    std::for_each(result.begin(), result.end(),
        [](char& c)
        {
            if (c == '.')
            c = '+';
        });
    return result;
}

// What a Device is transcoded to when the request names no codec of its own.
static const AVCodecID kDefaultSrtpVideoCodec = AV_CODEC_ID_VP8;
static const AVCodecID kDefaultSrtpAudioCodec = AV_CODEC_ID_PCM_MULAW;

// Neither H.264 nor Opus has a statically assigned RTP payload type, so both take one from the
// dynamic range (96-127). These are the values browsers use, which keeps the offer familiar.
constexpr int kH264PayloadType = 96;
constexpr int kOpusPayloadType = 111;

}

namespace nx::webrtc {

using namespace nx::network;

std::string Session::generateLocalUfrag()
{
    return generatePwd(4);
}

Session::Session(nx::vms::common::SystemContext* context,
    SessionPool* sessionPool,
    createDataProviderFactory providerFactory,
    const std::string& localUfrag,
    const nx::network::SocketAddress& address,
    const SessionConfig& config,
    const std::vector<nx::network::SocketAddress>& stunServers,
    Purpose purpose,
    std::shared_ptr<Reader> reader):
    m_SystemContext(context),
    m_aioThread(nx::network::SocketGlobals::aioService().findLeastUsedAioThread()),
    m_localUfrag(localUfrag),
    m_purpose(purpose),
    m_localAddress(address),
    m_pem(ssl::Context::instance()->getDefaultCertificate()),
    m_tracker(std::make_shared<Tracker>(this)),
    m_stunServers(stunServers),
    m_sessionPool(sessionPool),
    m_config(config)
{
    m_localPwd = generatePwd(24);
    m_dtls = std::make_shared<Dtls>(m_localUfrag, m_pem);
    m_transceiver = std::make_unique<Streamer>(this);

    if (m_purpose == Purpose::send)
    {
        NX_ASSERT(!reader, "A streaming session has nothing to push into a Reader");
        m_tracks = std::make_unique<TracksForSend>(this);
        m_consumer = std::make_shared<Consumer>(this);
        m_providerFactory = std::move(providerFactory);
    }
    else if (m_purpose == Purpose::recv)
    {
        m_tracks = std::make_unique<TracksForRecv>(this);
        auto video = std::make_unique<Track>(Track{
            .payloadType = kH264PayloadType,
            .trackType = TrackType::video,
            .offerState = TrackState::active,
        });
        m_tracks->addTrack(std::move(video));
        auto audio = std::make_unique<Track>(Track{
            .payloadType = kOpusPayloadType,
            .trackType = TrackType::audio,
            .offerState = TrackState::active,
        });
        m_tracks->addTrack(std::move(audio));

        m_transceiver = std::make_unique<Receiver>(this, std::move(reader));
        m_demuxer = std::make_unique<Demuxer>(m_tracks.get());
    }
}

Session::~Session()
{
    m_sessionPool->turnInfoFetcher().removeOauthInfoHandler(id());
    m_transceiver->stop();
    releaseTracker(); //< Should be guarded.
}

void Session::start(const QList<nx::network::SocketAddress>& addresses)
{
    int priority = IceCandidate::kIceMaxPriority;
    int index = 0;
    // TCP host candidates.
    for (const auto& address: addresses)
    {
        m_iceCandidates.push_back(
            IceCandidate::constructTcpHost(index++, priority--, address));
    }

    // UDP host candidates.
    for (const auto& address: addresses)
    {
        auto udpIce = std::make_unique<IceUdp>(m_sessionPool, m_config, m_aioThread);
        auto iceLocalAddress = udpIce->bind(address.address);
        if (iceLocalAddress)
        {
            m_iceCandidates.push_back(
                IceCandidate::constructUdpHost(
                    index++,
                    priority--,
                    *iceLocalAddress));
            m_udpIces.push_back(std::move(udpIce));
        }
    }

    // Srflx candidate.
    // Use first 2 accessible STUN servers from list.
    m_srflx = std::make_unique<Srflx>(m_localUfrag,
        m_stunServers,
        m_aioThread,
        [this](const nx::network::SocketAddress& mappedAddress,
            std::unique_ptr<nx::network::AbstractDatagramSocket>&& socket)
        {
            NX_DEBUG(this, "Got Srflx remote addres: %1, local address: %2",
                mappedAddress.toString(),
                socket ? socket->getLocalAddress().toString() : "null");
            // 1. Create IceUdp with given socket.
            nx::network::SocketAddress iceLocalAddress;
            if (socket && !mappedAddress.isNull())
            {
                iceLocalAddress = socket->getLocalAddress();

                NX_MUTEX_LOCKER lk(&m_mutex);
                m_punchedUdpIce = std::make_unique<IceUdp>(m_sessionPool, m_config, m_aioThread);
                m_punchedUdpIce->resetSocket(std::move(socket));
                if (m_remoteSrflx)
                    m_punchedUdpIce->sendBinding(*m_remoteSrflx.get(), describeUnsafe());
            }

            // 2. Add candidate to list.
            if (!mappedAddress.isNull())
            {
                IceCandidate srflxCandidate = IceCandidate::constructUdpSrflx(
                    IceCandidate::kIceMinIndex,
                    IceCandidate::kIceMaxPriority,
                    mappedAddress,
                    iceLocalAddress);
                addIceCandidate(std::move(srflxCandidate));
            }
        });

    m_relayIce = std::make_unique<IceRelay>(m_sessionPool,
        m_config,
        m_aioThread,
        id(),
        [this](const IceCandidate& candidate) { addIceCandidate(candidate); });

    m_sessionPool->turnInfoFetcher().fetchTurnInfo(
        id(),
        [this](const TurnServerInfo& info) {
            m_relayIce->startRelay(info);
        });
}

void Session::gotIceFromTracker(const IceCandidate& iceCandidate)
{
    NX_DEBUG(this, "Got ice srflx from peer: %1", iceCandidate.serialize());

    NX_MUTEX_LOCKER lk(&m_mutex);
    if (m_punchedUdpIce)
        m_punchedUdpIce->sendBinding(iceCandidate, describeUnsafe());
    m_remoteSrflx = std::make_unique<IceCandidate>(iceCandidate);
    m_relayIce->setRemoteSrflx(iceCandidate);
}

AbstractCameraDataProviderPtr Session::createProvider(
    nx::Uuid deviceId,
    std::optional<std::chrono::milliseconds> positionMs,
    nx::vms::api::StreamIndex stream,
    std::optional<float> speedOpt)
{
    auto provider = m_providerFactory(deviceId, positionMs, stream, speedOpt, m_localUfrag);
    if (!provider)
    {
        NX_WARNING(this, "No data provider for device %1", deviceId);
        return nullptr;
    }
    provider->setDeliveryRequirements(m_deliveryRequirements);
    provider->setStreamDataFilter(m_streamDataFilter);

    // The provider is keyed by the id of the resource the factory resolved, which is what the
    // calls below have to follow -- `deviceId` is only what was asked for.
    const auto providerId = provider->resource()->getId();
    if (this->provider(providerId))
    {
        // Adding it again would give it a second set of m-lines while m_providers kept the
        // provider it already has, and dropProvider() would then take down the one that streams.
        NX_WARNING(this, "Device %1 is in the session already", providerId);
        return nullptr;
    }

    // The video the client asked for cannot be made: transcoding is off in the server settings,
    // or the codec asked for cannot be sent. Leave the session as it was, with no offer round
    // spent on this Device.
    if (provider->hasVideo() && m_deliveryRequirements.transcodeVideo
        && !m_deliveryRequirements.videoConfig)
    {
        NX_WARNING(this, "The video asked for can't be made for device %1", providerId);
        return nullptr;
    }

    // Encoders come with the first packet of each track, see Consumer::encoderFor().
    addProvider(provider);
    sendOffer();

    return provider;
}

bool Session::removeProvider(nx::Uuid deviceId)
{
    if (!dropProvider(deviceId))
        return false;

    sendOffer();

    return true;
}

void Session::addDevice(nx::Uuid deviceId,
    std::optional<std::chrono::milliseconds> positionMs,
    nx::vms::api::StreamIndex stream,
    Consumer::StatusHandler handler)
{
    if (!NX_ASSERT(m_consumer))
        return;

    // Providers and the consumer belong to the session thread, which is not the caller's: the
    // signaling connection the call arrives on lives in a thread of its own.
    m_consumer->runInMuxingThread(
        [this, deviceId, positionMs, stream, handler = std::move(handler)]()
        {
            auto status = Consumer::StreamStatus::nodata;
            try
            {
                if (createProvider(deviceId, positionMs, stream, std::nullopt /*speedOpt*/))
                {
                    m_consumer->startProvidersIfNeeded(); // TODO It looks suspicious.
                    status = Consumer::StreamStatus::success;
                }
            }
            catch (const std::exception& e)
            {
                NX_WARNING(this, "Can't create provider: %1", e.what());
            }

            if (handler)
                handler(deviceId, status);
        });
}

void Session::removeDevice(nx::Uuid deviceId, Consumer::StatusHandler handler)
{
    if (!NX_ASSERT(m_consumer))
        return;

    m_consumer->runInMuxingThread(
        [this, deviceId, handler = std::move(handler)]()
        {
            const auto status = removeProvider(deviceId) ? Consumer::StreamStatus::success
                                                         : Consumer::StreamStatus::nodata;

            if (handler)
                handler(deviceId, status);
        });
}

std::shared_ptr<AbstractCameraDataProvider> Session::takeProvider(nx::Uuid deviceId)
{
    std::shared_ptr<AbstractCameraDataProvider> provider;
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        auto it = m_providers.find(deviceId);
        if (it == m_providers.end())
            return nullptr;
        provider = it->second;
        m_providers.erase(it);
    }
    provider->stop();
    return provider;
}

bool Session::dropProvider(nx::Uuid deviceId)
{
    if (!takeProvider(deviceId))
        return false;

    // Nothing of this Device is to be sent any more: what it has left in the queue would be
    // packetized under the ssrc of an m-line that is not its own by then.
    if (m_consumer)
        m_consumer->forgetDevice(deviceId);

    // The m-lines of the Device stay in the offer, rejected, until another Device takes them:
    // the client has seen them and they cannot disappear. Freed, they cannot shadow the tracks of
    // the same Device if it is added again.
    // NOTE: Tracks belongs to the session AIO thread, which every caller of this runs in. The
    // lock only mirrors addProvider(), where these tracks were added.
    NX_MUTEX_LOCKER lock(&m_mutex);
    m_tracks->freeTracks(deviceId);

    return true;
}

std::unique_ptr<Track> Session::makeTrack(nx::Uuid deviceId, TrackType trackType) const
{
    // Every codec is offered; the first one stands until the Device starts streaming.
    return std::make_unique<Track>(Track{
        .payloadType = offeredPayloadTypes(trackType).front(),
        .deviceId = deviceId,
        .trackType = trackType,
        .offerState = TrackState::active,
    });
}

void Session::addProvider(std::shared_ptr<AbstractCameraDataProvider> provider)
{
    const auto deviceId = provider->resource()->getId();

    NX_MUTEX_LOCKER lock(&m_mutex);
    if (m_stopped)
        return;

    if (provider->hasVideo())
        m_tracks->addTrack(makeTrack(deviceId, TrackType::video));

    if (provider->hasAudio())
        m_tracks->addTrack(makeTrack(deviceId, TrackType::audio));

    m_providers.emplace(deviceId, provider);
    provider->setDataConsumer(m_consumer);
}

void Session::setTranscodingParams(const nx::core::transcoding::Settings& transcodingSettings,
    std::optional<nx::vms::api::ResolutionData> resolution,
    std::optional<nx::vms::api::ResolutionData> resolutionWhenTranscoding,
    std::optional<QString> videoCodec)
{
    m_transcodingSettings = transcodingSettings;
    m_videoCodec = std::move(videoCodec);
    m_resolution = resolution;
    m_resolutionWhenTranscoding = resolutionWhenTranscoding;

    // Ignore aspect ratio if user specifies the full resolution.
    if (m_resolution && m_resolution->size.width() > 0)
        m_transcodingSettings.aspectRatio = QnAspectRatio();

    m_deliveryRequirements = makeDeliveryRequirements();
}

std::optional<QnFfmpegVideoTranscoder::Config> Session::videoTranscoderConfig() const
{
    QnFfmpegVideoTranscoder::Config config(m_sessionPool->transcodePolicy());
    config.targetCodecId = kDefaultSrtpVideoCodec;

    // The codec the request names wins over the default.
    if (const auto& requested = m_videoCodec)
    {
        const auto requestedCodecId = nx::transcoding::findEncoderCodecId(*requested);
        if (requestedCodecId == AV_CODEC_ID_NONE)
        {
            NX_DEBUG(this, "No encoder for the requested video codec '%1'", *requested);
            return std::nullopt;
        }

        if (!isCodecSupported(TrackType::video, requestedCodecId))
        {
            NX_DEBUG(this,
                "The requested video codec %1 can't be delivered via SRTP",
                requestedCodecId);
            return std::nullopt;
        }

        config.targetCodecId = requestedCodecId;
    }

    config.quality = Qn::StreamQuality::normal;
    config.rtpContatiner = true;

    if (m_resolution)
        config.outputResolutionLimit = m_resolution->size;
    else if (m_resolutionWhenTranscoding)
        config.outputResolutionLimit = m_resolutionWhenTranscoding->size;
    config.useMultiThreadEncode =
        nx::transcoding::useMultiThreadEncode(config.targetCodecId, config.outputResolutionLimit);

    config.params = suggestMediaStreamParams(config.targetCodecId, config.quality);
    return config;
}

AbstractCameraDataProvider::DeliveryRequirements Session::makeDeliveryRequirements() const
{
    AbstractCameraDataProvider::DeliveryRequirements requirements{
        // Only for what the client asked for: a resolution, a codec, a filter.
        .transcodeVideo = m_transcodingSettings.isTranscodingRequired() || m_resolution.has_value()
            || m_videoCodec.has_value(),
        .videoSettings = m_transcodingSettings,
        .audioCodecs = supportedCodecs(TrackType::audio),
        .audioCodec = kDefaultSrtpAudioCodec,
    };

    // The setting covers video only; audio is transcoded regardless.
    if (m_sessionPool->transcodePolicy().disableTranscoding)
    {
        NX_DEBUG(this,
            "Video transcoding is disabled in the server settings, so a Device can only stream "
            "the video codecs SRTP takes as they are");
    }
    else
    {
        requirements.videoConfig = videoTranscoderConfig();
    }

    return requirements;
}

Receiver* Session::receiver() const
{
    // The Receiver is built in the constructor for Purpose::recv and never replaced, so the
    // purpose alone tells what m_transceiver holds.
    return m_purpose == Purpose::recv ? static_cast<Receiver*>(m_transceiver.get()) : nullptr;
}

void Session::setAddress(const nx::network::SocketAddress& address)
{
    m_localAddress = address;
}

std::shared_ptr<nx::metric::Storage> Session::metrics() const
{
    return m_SystemContext->metrics();
}

std::optional<SessionDescription> Session::describe() const
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    if (isLocked())
        return std::nullopt;

    return describeUnsafe();
}

SessionDescription Session::describeUnsafe() const
{
    return SessionDescription
    {
        .id = m_localUfrag,
        .remoteUfrag = m_sdpParseResult.iceUfrag,
        .localPwd = m_localPwd,
        .dtls = m_dtls
    };
}

std::string Session::dataChannelSdp(bool isBundleTag) const
{
#define ENDL "\r\n";
    std::string sdp;
    // As the tag of the BUNDLE group this m-line holds the address:port the group shares; as any
    // other bundled one it is `bundle-only` on port 0 (RFC 8843 section 7.5).
    const auto port = isBundleTag ? m_localAddress.port : 0;
    sdp += "m=application " + std::to_string(port) + " UDP/DTLS/SCTP webrtc-datachannel" ENDL;
    sdp += "a=mid:" + std::to_string(kDataChannelMid) + ENDL;
    // Port in SCTP level.
    sdp += "a=sctp-port:" + std::to_string(kDefaultSctpPort) + ENDL;
    // SCTP max message size.
    sdp += "a=max-message-size:" + std::to_string(kSctpMaxMessageSize) + ENDL;
    if (!isBundleTag)
        sdp += "a=bundle-only" ENDL;
    /* https://datatracker.ietf.org/doc/html/rfc3264#section-5.1
     * If the offerer wishes to only send media on a stream to its peer, it
     * MUST mark the stream as sendonly with the "a=sendonly" attribute.
     * */
    sdp += "a=sendrecv" ENDL;
    /* 'actpass' due to bug in old Chromium. Actually, for incoming connection, should be 'passive':
     * https://datatracker.ietf.org/doc/html/rfc4145#section-4 */
    sdp += "a=setup:actpass" ENDL;
    return sdp;
}

std::string Session::constructFingerprint() const
{
    ssl::CertificateView certificateView(m_pem.certificate().x509());
    auto fingerprint = certificateView.sha256();
    std::string result = "a=fingerprint:sha-256 ";
    constexpr char hexDigits[] = "0123456789ABCDEF";
    for (size_t i = 0; i < fingerprint.size(); ++i)
    {
        if (i != 0)
            result += ':';
        result += hexDigits[(fingerprint[i] >> 4) & 0xf];
        result += hexDigits[fingerprint[i] & 0xf];
    }
    return result;
}

std::string Session::constructSdp(BundleTag* bundleTag)
{
    const auto port = m_localAddress.port;

    // An m-line with nothing to describe is still offered, rejected, so that the client keeps
    // every m-line it has seen. Such an m-line is out of the BUNDLE group, which may name only
    // m-lines the offer carries, or the client rejects the offer whole. The first m-line of the
    // group is its tag; with no track left in the group that is the data channel m-line.
    std::string mediaSections;
    std::string bundleMids;
    int tagMid = kDataChannelMid;
    int tagIndex = (int) m_tracks->tracks().size();
    int mLineIndex = 0;
    for (const auto& [_, track]: m_tracks->tracks())
    {
        const auto media = m_tracks->getSdpForTrack(track.get(), port);
        if (media.empty())
        {
            mediaSections += m_tracks->rejectedSdpForTrack(track.get());
            ++mLineIndex;
            continue;
        }

        // The tag holds the address:port the whole group shares, and is the only bundled m-line
        // that is not `bundle-only` (RFC 8843 section 7.5) -- which is why the ICE candidates
        // name it, see Tracker::sendIce().
        const bool isTag = bundleMids.empty();
        if (isTag)
        {
            tagMid = track->mid;
            tagIndex = mLineIndex;
        }
        bundleMids += " " + std::to_string(track->mid);
        mediaSections += media;
        if (!isTag)
            mediaSections += "a=bundle-only\r\n";
        ++mLineIndex;
    }
    bundleMids += " " + std::to_string(kDataChannelMid);
    if (bundleTag)
        *bundleTag = {tagMid, tagIndex};

    std::string sdp;
    std::string localAddress =
        (m_localAddress.address.isPureIpV6() ? "IP6 " : "IP4 ")
        + m_localAddress.address.toString();
#define ENDL "\r\n";
    sdp += "v=0" ENDL;
    sdp += "o=- 4833640938783375127 " + std::to_string(m_version++) + " IN " + localAddress + ENDL;
    sdp += "s=-" ENDL;
    sdp += "c=IN " + localAddress + ENDL;
    sdp += "t=0 0" ENDL;
    // Lite agent implementation.
    sdp += "a=ice-lite" ENDL;
    // Fingerprint of certificate which will be used for DTLS.
    sdp += constructFingerprint() + ENDL;
    // Every m-line the offer carries, the data channel one last.
    sdp += "a=group:BUNDLE" + bundleMids + ENDL;
    // Inform that ice candidates will be sent later.
    sdp += "a=ice-options:trickle" ENDL;
    // Probably unused.
    sdp += "a=msid-semantic: WMS *" ENDL;

    sdp += "a=ice-ufrag:" + m_localUfrag + ENDL;
    sdp += "a=ice-pwd:" + m_localPwd + ENDL;

    sdp += mediaSections;
    sdp += dataChannelSdp(tagMid == kDataChannelMid);
    return sdp;
}

bool Session::processSdpAnswer(const std::string& sdp)
{
    m_sdpParseResult = SdpParseResult::parse(sdp);
    NX_DEBUG(this, "Sdp parsed, got remote: %1/%2", m_sdpParseResult.iceUfrag, m_sdpParseResult.icePwd);

    if (m_sdpParseResult.fingerprint.type == Fingerprint::Type::none)
    {
        NX_DEBUG(this, "No DTLS fingerprint in answer");
        return false;
    }
    m_dtls->setFingerprint(m_sdpParseResult.fingerprint);

    if (m_sdpParseResult.tracksState[kDataChannelMid] != TrackState::active)
    {
        NX_DEBUG(
            this, "Tracks in offer and answer does not match (application track doesn't exists)");
        return false;
    }

    if (!m_tracks->examineSdp(sdp))
    {
        NX_DEBUG(this, "SDP examination failed");
        return false;
    }

    // There is no second offer to try, so the answer is the last word on every track. One the
    // client did not take is not offered as active any more, and nothing is packetized for it,
    // see Consumer::encoderFor().
    //
    // How many of its offered tracks the client took, per Device: one that is in here with none
    // taken streams nothing at all.
    std::map<nx::Uuid, int> acceptedPerDevice;
    std::vector<Track*> refused;
    // Devices streaming a codec the client did not take.
    std::set<nx::Uuid> codecNotTaken;
    int offeredTracks = 0;
    int acceptedTracks = 0;

    const auto& answered = m_sdpParseResult.tracksState;
    for (auto& [_, track]: m_tracks->tracks())
    {
        if (track->offerState != TrackState::active)
            continue;

        // An answer carries an m-line for each one of the offer it answers (RFC 3264 section 6),
        // so a mid it says nothing about belongs to an m-line it has never been offered -- a
        // Device added while the client was still answering an earlier offer. Reading that
        // silence as a refusal would drop a Device the client has not been asked about yet, or
        // end the session, if it were the only one streaming by then.
        const auto state = answered.find(track->mid);
        if (state == answered.end())
            continue;

        ++offeredTracks;
        auto& accepted = acceptedPerDevice[track->deviceId];
        if (state->second == TrackState::active)
        {
            ++accepted;
            ++acceptedTracks;

            // Of the codecs the m-line offers, the ones the client says it can decode. Only
            // these can be streamed on it, now or after a codec change, see
            // Consumer::encoderFor().
            std::set<int> negotiated;
            if (const auto answered = m_sdpParseResult.trackPayloadTypes.find(track->mid);
                answered != m_sdpParseResult.trackPayloadTypes.end())
            {
                for (const int payloadType: offeredPayloadTypes(track->trackType))
                {
                    if (answered->second.contains(payloadType))
                        negotiated.insert(payloadType);
                }
            }

            if (negotiated.empty())
            {
                // An m-line is not accepted without a format in common, so this is an answer
                // that says one thing in its format list and another in its group attribute.
                // Go by the latter: the codec being streamed is the one it just accepted.
                NX_DEBUG(this,
                    "The answer takes track %1 of device %2 but none of the codecs it offers",
                    track->mid,
                    track->deviceId);
                negotiated.insert(track->payloadType);
            }

            track->negotiatedPayloadTypes = std::move(negotiated);

            // A Device may have started streaming before the answer, see Consumer::encoderFor().
            if (track->encoder && !track->negotiatedPayloadTypes.contains(track->payloadType))
            {
                NX_DEBUG(this,
                    "The client did not take payload type %1 of track %2, device %3",
                    track->payloadType,
                    track->mid,
                    track->deviceId);
                codecNotTaken.insert(track->deviceId);
            }
            continue;
        }

        NX_DEBUG(
            this, "Track %1 of device %2 was rejected by the client", track->mid, track->deviceId);
        track->offerState = TrackState::inactive;
        refused.push_back(track.get());
    }

    // Nothing of what was offered is going to be played, and no later offer can change that, so
    // let the client see the session end instead of waiting out the keep-alive for media that
    // will never come.
    if (offeredTracks > 0 && acceptedTracks == 0)
    {
        NX_DEBUG(this, "The client took none of the %1 tracks offered", offeredTracks);
        return false;
    }

    // A Device left without a single track streams nothing, and the client has said as much
    // itself, so there is nothing to renegotiate and no offer to send.
    for (const auto& [deviceId, accepted]: acceptedPerDevice)
    {
        if (accepted > 0 || deviceId.isNull())
            continue;

        NX_DEBUG(this, "No track of device %1 was taken by the client, drop it", deviceId);
        dropProvider(deviceId);
        codecNotTaken.erase(deviceId);
    }

    for (const auto& deviceId: codecNotTaken)
    {
        if (m_consumer)
            m_consumer->stopDevice(deviceId, Consumer::StreamStatus::codecNotSupported);
    }

    // A refused m-line is answered with port 0 and left out of the BUNDLE group, which stops the
    // transceiver behind it for good, so offering it again as a live, bundled m-line under the
    // same mid is what RFC 8829 section 5.2.2 forbids -- and the client is free to reject the
    // whole offer over it, taking down the tracks it did take along with it. Hand the m-line
    // back instead: from here on it is offered rejected, like any other free one, until
    // addTrack() gives it to another Device under a mid of its own.
    for (Track* track: refused)
    {
        if (track->deviceId.isNull())
            continue; //< Its Device took nothing of the offer and is gone, m-lines and all.

        // NOTE: the lock mirrors the one in dropProvider(), see the note there.
        NX_MUTEX_LOCKER lock(&m_mutex);
        m_tracks->freeTrack(track);
    }

    return true;
}

const std::vector<IceCandidate> Session::getIceCandidates() const
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    return m_iceCandidates;
}

bool Session::lock()
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    if (isLocked())
        return false;

    NX_DEBUG(this, "Locked session");
    m_timer.invalidate();
    return true;
}

void Session::unlock()
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    NX_DEBUG(this, "Unlocked session");
    m_timer.restart();
}

bool Session::hasExpired(std::chrono::milliseconds timeout) const
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    return m_timer.isValid() && m_timer.hasExpired(timeout);
}

void Session::addIceCandidate(const IceCandidate& iceCandidate)
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    int index = IceCandidate::kIceMinIndex;
    int priority = IceCandidate::kIceMaxPriority;
    if (!m_iceCandidates.empty())
    {
        index = m_iceCandidates.back().foundation + 1;
        priority = m_iceCandidates.back().priority - 1;
    }
    m_iceCandidates.push_back(iceCandidate);
    m_iceCandidates.back().foundation = index;
    m_iceCandidates.back().priority = priority;

    if (m_tracker)
        m_tracker->onIceCandidate(m_iceCandidates.back());
}

std::shared_ptr<Tracker> Session::tracker()
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    return m_tracker;
}

void Session::sendOffer()
{
    if (auto tracker = this->tracker(); tracker && tracker->isStarted())
        tracker->sendOffer();
}

void Session::releaseTracker()
{
    std::shared_ptr<Tracker> tracker; //< Destroyed after the lock is released.
    NX_MUTEX_LOCKER lk(&m_mutex);
    std::swap(tracker, m_tracker);
}

std::shared_ptr<AbstractCameraDataProvider> Session::provider(nx::Uuid deviceId) const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    auto it = m_providers.find(deviceId);
    return it != m_providers.end() ? it->second : nullptr;
}

std::vector<std::shared_ptr<AbstractCameraDataProvider>> Session::allProviders() const
{
    NX_MUTEX_LOCKER lk(&m_mutex);
    std::vector<std::shared_ptr<AbstractCameraDataProvider>> result;
    for (const auto& [_, p]: m_providers)
        result.push_back(p);
    return result;
}

void Session::stopAllProviders()
{
    decltype(m_providers) providers;
    {
        NX_MUTEX_LOCKER lk(&m_mutex);
        std::swap(providers, m_providers);
        m_stopped = true;
    }
    for (const auto& [_, provider]: providers)
        provider->stop();
}

std::string Session::idForToStringFromPtr() const
{
    return m_localUfrag;
}

} // namespace nx::webrtc
