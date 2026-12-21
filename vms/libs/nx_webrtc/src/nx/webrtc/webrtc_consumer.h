// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <deque>
#include <expected>
#include <map>
#include <optional>

#include <nx/network/aio/basic_pollable.h>
#include <nx/network/http/http_types.h>
#include <nx/rtp/rtcp.h>
#include <nx/rtp/rtp.h>
#include <rtsp/rtp_universal_encoder.h>

#include "abstract_camera_data_provider.h"
#include "webrtc_tracks.h"

namespace nx::webrtc {

class Session;
class Streamer;

using namespace nx::network;

class NX_WEBRTC_API Consumer
{
public:
    enum StreamStatus : int
    {
        wait = http::StatusCode::_continue, //< Don't know result at this moment.
        success = http::StatusCode::ok, //< Success.
        reconnect = http::StatusCode::movedPermanently, //< Only a reconnect can resume the stream.
        forbidden = http::StatusCode::forbidden, //< No right to view this timestamp.
        nodata = http::StatusCode::notFound, //< No provider for this timestamp, can't seek.
        //< The Device changed to a codec the client did not accept in its answer, and no offer
        //< can add one it cannot decode: its stream is over. See encoderFor().
        codecNotSupported = http::StatusCode::unsupportedMediaType,
    };
    // Called with the stream the status is of, see AbstractCameraDataProvider::streamId().
    using StatusHandler = std::function<void(nx::Uuid streamId, StreamStatus)>;

    /** Tells if the user of the session may view the Device at this time; DATETIME_NOW is Live. */
    using SeekGuard =
        std::function<bool(const QnVirtualCameraResourcePtr& device, int64_t timestampUs)>;

public:
    Consumer(Session* session);
    virtual ~Consumer();

    /**
     * Makes seek() ask `guard` before it moves a stream, and report `forbidden` if it refuses. The
     * position a stream is added at is checked by its creator; a seek changes it afterwards.
     * To be called before the session gets its ICE. Every seek is allowed if not called.
     */
    void setSeekGuard(SeekGuard guard) { m_seekGuard = std::move(guard); }

    // Queues `data` of the stream `streamId`, see AbstractCameraDataProvider::streamId().
    void putData(nx::Uuid streamId, const QnConstAbstractMediaDataPtr& data);

    // API for Streamer.
    void startStream(Streamer* streamer);
    void handleSrtp(std::vector<uint8_t> buffer);
    // The commands below apply to the stream `streamId`, or to every stream for a null one.
    void seek(nx::Uuid streamId, int64_t timestampUs, StatusHandler handler);
    void startProvidersIfNeeded();
    void changeQuality(nx::Uuid streamId, nx::vms::api::StreamIndex stream, StatusHandler handler);
    void pause(nx::Uuid streamId, StatusHandler handler);
    void resume(nx::Uuid streamId, StatusHandler handler);
    void nextFrame(nx::Uuid streamId, StatusHandler handler);
    // See AbstractCameraDataProvider::setSpeed().
    void setSpeed(nx::Uuid streamId, float speed, StatusHandler handler);
    void onDataSent(bool success);
    // Drops what is queued for a stream that sends no more, and its timestamp throttling.
    void forgetStream(nx::Uuid streamId);

    // Stops a stream whose media is not deliverable, drops its queue and tells the client why.
    // Posted to the session thread, so it may be called from any thread and under any lock.
    void stopStream(nx::Uuid streamId, StreamStatus status);
    // Of the last packet sent; where a reconnect resumes the stream.
    int64_t lastTimestampMs() const { return m_lastTimestampMs; }
    void setSendTimestampInterval(std::chrono::milliseconds interval);

    // The SRTP keys of the session, for every encoder. Called in the session thread.
    void setSrtpEncryptionData(const nx::rtsp::EncryptionData& data);

    /**
     * The encoder for `media`, built on the first packet of a track and rebuilt on a codec
     * change, with no SDP exchanged. Null for media that is not sent; `codecNotSupported` when
     * its codec cannot be delivered. Called in the session thread.
     */
    std::expected<QnUniversalRtpEncoder*, StreamStatus> encoderFor(
        nx::Uuid streamId, const QnConstAbstractMediaDataPtr& media);

    bool canAcceptData() const;
    std::string idForToStringFromPtr() const;

    /**
     * Runs func in the session AIO thread (Session::aioThread()), the one that owns this consumer,
     * the encoders and the providers. Anything touching that state must go through here, because
     * the ICE does not necessarily live in the same thread -- IceTcp has its own, see
     * startStream().
     */
    void runInMuxingThread(std::function<void()>&& func);

private:
    friend class Ice;

    // Streaming related.
    void processNextData();
    void sendMetadata(nx::Uuid streamId, const QnConstCompressedMetadataPtr& metadata);
    void sendCannotDecryptMedia(nx::Uuid streamId, const QnConstCompressedMetadataPtr& metadata);
    // Sends the client the timestamps of the packet `rtpEncoder` has just sent, at most once per
    // m_sendTimestampInterval for each stream.
    void reportTimestamp(nx::Uuid streamId,
        const QnConstAbstractMediaDataPtr& media,
        const QnUniversalRtpEncoder& rtpEncoder);
    // Applies `action` to the provider of `streamId`, or to every provider for a null one, in the
    // session thread, and reports `success`, or `nodata` if it fails or there is no provider.
    void forStreams(nx::Uuid streamId,
        StatusHandler handler,
        std::function<bool(AbstractCameraDataProvider&)> action);
    void handleRtcp(uint8_t* data, int size);
    void stopUnsafe();
    // stopStream() for the session thread, outside the locks of the providers.
    void stopStreamUnsafe(nx::Uuid streamId, StreamStatus status);

    // Encoding.
    Track* trackOf(nx::Uuid streamId, const QnConstAbstractMediaDataPtr& media) const;
    // Builds the encoder of `track` around the codec of `media`, see encoderFor().
    bool switchCodec(Track* track, const QnConstAbstractMediaDataPtr& media);

private:
    // Main.
    nx::vms::server::MediaQueue m_mediaQueue;
    // Set from the ICE thread, read in the session thread, see stopUnsafe().
    std::atomic<bool> m_needStop{false};
    nx::network::aio::BasicPollable m_pollable;
    Session* m_session = nullptr;
    Streamer* m_streamer = nullptr;
    // Per stream: a Session streams any number of them, and the client tells them apart by the
    // streamId of the message, see reportTimestamp().
    std::map<nx::Uuid, int64_t> m_lastReportedTimestampUs;
    int64_t m_lastTimestampMs = 0;
    std::chrono::milliseconds m_sendTimestampInterval {1000};
    SeekGuard m_seekGuard;
    bool m_sendInProgress = false;
    // The Archive delegate repeats cannotDecryptMedia for the same packet until it is decrypted,
    // so the last reported packet is kept per stream, as a session can stream several ones, to
    // report it once. Reset on seek and on start, to report the packet again.
    std::map<nx::Uuid, int64_t> m_undecryptableTimestampsUs;
    const std::string m_sessionId;

    // Set by the DTLS handshake.
    std::optional<nx::rtsp::EncryptionData> m_encryptionData;
    std::unique_ptr<nx::rtsp::SrtpDecryptor> m_decryptor;
};

} // namespace nx::webrtc
