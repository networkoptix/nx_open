// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/network/ssl/certificate.h>
#include <nx/network/ssl/context.h>
#include <nx/vms/api/data/resolution_data.h>

#include "abstract_camera_data_provider.h"
#include "webrtc_consumer.h"
#include "webrtc_demuxer.h"
#include "webrtc_ice.h"
#include "webrtc_reader.h"
#include "webrtc_tracks.h"

namespace nx::webrtc {

static const int kDataChannelMid = 128;

class SessionPool;
class Tracker;
class AbstractIceDelegate;
class Receiver;
class IceUdp;
class IceRelay;
class Srflx;
class Session;
class ConnectionProcessor;

class NX_WEBRTC_API Session
{
public:
    static std::string generateLocalUfrag();

    Session(nx::vms::common::SystemContext* context,
        SessionPool* sessionPool,
        createDataProviderFactory providerFactory,
        const std::string& localUfrag,
        const nx::network::SocketAddress& address,
        const SessionConfig& config,
        const std::vector<nx::network::SocketAddress>& m_stunServers,
        Purpose purpose,
        // Required for Purpose::recv, and must be null for any other purpose.
        std::shared_ptr<Reader> reader);
    ~Session();

    void start(const QList<nx::network::SocketAddress>& addresses);
    void setAddress(const nx::network::SocketAddress& address);
    // Builds the next offer. The tag of its BUNDLE group, which a trickled ICE candidate names, is
    // always the data channel: the first m-line, of mid kDataChannelMid.
    std::string constructSdp();
    // Applies the answer to this session. Returns false if it leaves the session unusable.
    bool processSdpAnswer(const std::string& sdp);
    Purpose purpose() const { return m_purpose; }
    std::string id() const { return m_localUfrag; }
    std::optional<SessionDescription> describe() const;
    const std::vector<IceCandidate> getIceCandidates() const;

    const nx::network::ssl::Pem& getPem() const { return m_pem; }
    void addIceCandidate(const IceCandidate& iceCandidate);
    std::shared_ptr<Tracker> tracker();

    /** Receives an offer the Session has just constructed. */
    using OfferHandler = std::function<void(const std::string& sdp)>;
    /**
     * Set by a signaling implementation which does not use Tracker, such as the JSON-RPC methods:
     * without it an offer born inside the Session (a Device added or removed, a refused track)
     * would never reach the client.
     */
    void setOfferHandler(OfferHandler handler);
    /**
     * Sends a new offer via whatever signaling this Session was set up with. To be called in
     * aioThread(), which owns the tracks the offer describes.
     */
    void sendOffer();

    /** Receives a local ICE candidate as soon as it is known. */
    using IceCandidateHandler = std::function<void(const IceCandidate&)>;
    /**
     * Set by a signaling implementation which does not use Tracker, such as the JSON-RPC methods.
     * Without it the candidates which are resolved asynchronously, the srflx and the relay ones,
     * would never reach the client.
     */
    void setIceCandidateHandler(IceCandidateHandler handler);
    void releaseTracker();

    SessionPool* sessionPool() const { return m_sessionPool; }

    /**
     * Every pollable object owned by this session (Consumer, Tracker, Srflx and all the ICEs
     * created here) lives in this single AIO thread. Keeping them together is what allows
     * Consumer to be bound to its AIO thread once and never be rebound: moving a BasicPollable
     * between AIO threads while posted calls for it are still queued in the old one is undefined
     * behavior (see BasicPollable::bindToAioThread), and the posts come from provider threads at
     * arbitrary moments, so there is no safe point to do it at.
     * NOTE: IceTcp is the exception: it is created by the TCP listener before any session is
     * known, so it keeps its own AIO thread. That is fine, since every Ice method Consumer uses
     * is thread-safe.
     */
    nx::network::aio::AbstractAioThread* aioThread() const { return m_aioThread; }
    void setStreamDataFilter(nx::vms::api::StreamDataFilters filter) { m_streamDataFilter = filter; }
    /** Applies to the streams attached after this call, see attachProvider(). */
    void setTranscodingParams(const nx::core::transcoding::Settings& transcodingParams,
        std::optional<nx::vms::api::ResolutionData> resolution,
        std::optional<nx::vms::api::ResolutionData> resolutionWhenTranscoding,
        std::optional<QString> videoCodec = std::nullopt);
    std::shared_ptr<nx::metric::Storage> metrics() const;
    // Null unless this is a Purpose::recv session. Owns the Reader the session pushes into.
    Receiver* receiver() const;
    Demuxer* demuxer() { return m_demuxer.get(); }
    Tracks* tracks() { return m_tracks.get(); }
    // Keyed by AbstractCameraDataProvider::streamId(): a Device may stream more than once.
    std::shared_ptr<AbstractCameraDataProvider> provider(nx::Uuid streamId) const;
    std::vector<std::shared_ptr<AbstractCameraDataProvider>> allProviders() const;
    Consumer* consumer() { return m_consumer.get(); }
    AbstractIceDelegate* transceiver() { return m_transceiver.get(); }
	void gotIceFromTracker(const IceCandidate& iceCandidate);
    void stopAllProviders();

    /**
     * Adds a stream of `deviceId` to the session, which gets an m-line of each of its tracks in
     * the next offer. Its id is the streamId() of the provider returned. A Device can be added
     * again, as another stream with its own m-lines and position.
     */
    AbstractCameraDataProviderPtr createProvider(
        nx::Uuid deviceId,
        std::optional<std::chrono::milliseconds> positionMs,
        nx::vms::api::StreamIndex stream,
        std::optional<float> speedOpt);

    /**
     * The first half of createProvider(): only makes the provider, leaving the session as it
     * is. The factory may block, e.g. on a connection to the Server of the Device, so this is not
     * to be called in an AIO thread, aioThread() included, which would wait for itself then.
     */
    AbstractCameraDataProviderPtr makeProvider(nx::Uuid deviceId,
        std::optional<std::chrono::milliseconds> positionMs,
        nx::vms::api::StreamIndex stream,
        std::optional<float> speedOpt);

    /**
     * The second half of createProvider(): adds a stream of a provider made by makeProvider() to
     * the session, with the transcoding params set by now. The tracks are read by Consumer in
     * aioThread() without a lock, so this is to be called there once the session is streaming.
     * @return False if the video asked for cannot be made, which leaves the session as it was.
     */
    bool attachProvider(const AbstractCameraDataProviderPtr& provider);

    /**
     * @return false, if session already locked.
     * NOTE: Cancel session deletion timer for keepAliveTimeoutSec and lock the session for other
     * ices.
     */
    bool lock();
    /**
     * NOTE: Starts session deletion timer for keepAliveTimeoutSec if no refs found.
     */
    void unlock();
    bool hasExpired(std::chrono::milliseconds timeout) const;

    bool removeProvider(nx::Uuid streamId);

    std::string idForToStringFromPtr() const;

private:
    std::string dataChannelSdp() const;
    std::string constructFingerprint() const;
    AbstractCameraDataProvider::DeliveryRequirements makeDeliveryRequirements() const;
    // Empty when the codec asked for has no encoder or cannot be delivered.
    std::optional<QnFfmpegVideoTranscoder::Config> videoTranscoderConfig() const;
    std::unique_ptr<Track> makeTrack(nx::Uuid streamId, TrackType trackType) const;
    /** @return False if the session is stopped, which leaves it and the provider as they were. */
    bool addProvider(std::shared_ptr<AbstractCameraDataProvider> provider);
    // Detaches the provider of `streamId` from the session and stops it, leaving its tracks alone.
    std::shared_ptr<AbstractCameraDataProvider> takeProvider(nx::Uuid streamId);
    // Takes the stream out of the session, with its queue and m-lines, sending no offer.
    bool dropProvider(nx::Uuid streamId);
    SessionDescription describeUnsafe() const;

private:
    mutable nx::Mutex m_mutex;

    nx::vms::common::SystemContext* m_SystemContext = nullptr;
    nx::network::aio::AbstractAioThread* const m_aioThread;
    std::string m_localPwd;
    const std::string m_localUfrag;
    Purpose m_purpose = Purpose::send;
    std::unique_ptr<Tracks> m_tracks;
    std::unique_ptr<AbstractIceDelegate> m_transceiver;
    // Keyed by stream id. Streaming side. Can be empty.
    std::map<nx::Uuid, std::shared_ptr<AbstractCameraDataProvider>> m_providers;
    std::shared_ptr<Consumer> m_consumer; //< Streaming side. Can be null.
    std::unique_ptr<Demuxer> m_demuxer; //< Receiving side. Can be null.
    SdpParseResult m_sdpParseResult;
    nx::network::SocketAddress m_localAddress;
    nx::network::ssl::Pem m_pem;

    /* Note that Session pointer is shared between Tracker, SessionPool, and one Ice
     * (which locked this Session first).
     * Session life-time comprises 2 state: locked and unlocked.
     * Session's state change is provided by methods SessionPool::lock() and SessionPool::unlock().
     * In 'unlocked' state, Session should be used only from Tracker.
     * In 'locked' state, Session should be used only from Ice.
     * But, the fields 'm_tracker', 'm_iceCandidates' and 'm_dtls' can be used in any state.
     * So, access to these fields should be guarded by this mutex.
     * */
    std::shared_ptr<Tracker> m_tracker;
    OfferHandler m_offerHandler;
    IceCandidateHandler m_iceCandidateHandler;
    std::shared_ptr<Dtls> m_dtls;
    std::vector<IceCandidate> m_iceCandidates;

    // Transcoding output stream.
    nx::core::transcoding::Settings m_transcodingSettings;
    // The video codec the request asked for, if any.
    std::optional<QString> m_videoCodec;
    std::optional<nx::vms::api::ResolutionData> m_resolution;
    std::optional<nx::vms::api::ResolutionData> m_resolutionWhenTranscoding;
    AbstractCameraDataProvider::DeliveryRequirements m_deliveryRequirements;

    bool m_stopped = false;
    nx::vms::api::StreamDataFilters m_streamDataFilter{nx::vms::api::StreamDataFilter::media};
    createDataProviderFactory m_providerFactory;
    int m_version = 1;

    std::vector<std::unique_ptr<IceUdp>> m_udpIces;
    std::unique_ptr<IceUdp> m_punchedUdpIce;
    std::unique_ptr<IceRelay> m_relayIce;
    std::unique_ptr<Srflx> m_srflx;
    std::unique_ptr<IceCandidate> m_remoteSrflx;
    std::vector<nx::network::SocketAddress> m_stunServers;
    SessionPool* m_sessionPool;
    SessionConfig m_config;


    // Timer for carbage collector in SessionPool.
    nx::utils::ElapsedTimer m_timer{ nx::utils::ElapsedTimerState::started};
    bool isLocked() const { return !m_timer.isValid(); }
};

} // namespace nx::webrtc
