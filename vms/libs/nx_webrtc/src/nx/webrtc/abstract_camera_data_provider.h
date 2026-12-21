// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <optional>
#include <set>

#include <audit/audit_manager_fwd.h>
#include <core/dataconsumer/abstract_data_receptor.h>
#include <nx/media/annexb_to_mp4.h>
#include <nx/streaming/abstract_archive_stream_reader.h>
#include <nx/streaming/abstract_data_consumer.h>
#include <transcoding/media_transcoder.h>
#include "media_queue.h"

namespace nx::metric { struct Storage; }

namespace nx::webrtc {

class Consumer;

class NX_WEBRTC_API AbstractCameraDataProvider:
    public QnAbstractMediaDataReceptor
{
public:
    int64_t getPosition() const { return m_positionUs; }
    void setPosition(int64_t positionUs)
    {
        m_positionUs = (positionUs >= 0 ? positionUs : DATETIME_NOW);
    }
    virtual bool isStarted() const = 0;

    /**
     * Set by the Session as it adds the provider. `streamId` tells this stream apart from any
     * other of the session, of the same Device too, and goes with every packet handed over.
     */
    void setDataConsumer(std::weak_ptr<Consumer> consumer, nx::Uuid streamId);
    nx::Uuid streamId() const { return m_streamId; }

public: // Initialize.
    void setAuditHandle(const AuditHandle& handle) { m_auditHandle = handle; }

    // What to transcode, and into what. Set once by the Session, before the stream starts; what
    // is not transcoded goes as it is, and the consumer stops a codec it cannot send.
    struct DeliveryRequirements
    {
        // Only when the client asked for a codec, a resolution or a filter.
        bool transcodeVideo = false;
        // Empty when transcoding is turned off in the server settings.
        std::optional<QnFfmpegVideoTranscoder::Config> videoConfig;
        nx::core::transcoding::Settings videoSettings;
        // Audio is transcoded into `audioCodec` whenever its codec is not among these.
        std::set<AVCodecID> audioCodecs;
        AVCodecID audioCodec = AV_CODEC_ID_NONE;
    };
    virtual void setDeliveryRequirements(DeliveryRequirements requirements) = 0;

    // Whether the Device has video and whether its audio is sent, as its resource and the request
    // tell rather than its stream, so a track is there before the first frame comes.
    virtual bool hasVideo() const = 0;
    virtual bool hasAudio() const = 0;

    virtual void setStreamDataFilter(nx::vms::api::StreamDataFilters /*filter*/) = 0;

    virtual QnVirtualCameraResourcePtr resource() = 0;

public: // Playback.
    virtual bool isLiveMode() const = 0;
    virtual bool paused() const = 0;
    virtual bool play(int64_t positionUs) = 0;
    virtual bool changeQuality(nx::vms::api::StreamIndex stream) = 0;
    virtual bool pause() = 0;
    virtual bool resume() = 0;
    virtual bool nextFrame() = 0;
    /**
     * Plays the archive `speed` times faster than real time, slower below 1. Live goes on as it
     * is, and the archive played afterwards takes the speed.
     */
    virtual bool setSpeed(float speed) = 0;
    virtual void stop() = 0;

    /**
     * Stops data production until the next play(), keeping no state of its own: unlike pause(),
     * this leaves paused() and nextFrame() alone. Called when the client cannot decode what the
     * Device produces any more, see Consumer::encoderFor().
     */
    virtual void suspend() = 0;

protected:
    int64_t m_positionUs = DATETIME_NOW;
    AuditHandle m_auditHandle;
    std::weak_ptr<Consumer> m_consumer;
    nx::Uuid m_streamId;
};

using AbstractCameraDataProviderPtr = std::shared_ptr<AbstractCameraDataProvider>;

using createDataProviderFactory = nx::MoveOnlyFunc<AbstractCameraDataProviderPtr(
    nx::Uuid /*deviceId*/,
    std::optional<std::chrono::milliseconds> /*positionMs*/,
    nx::vms::api::StreamIndex /*stream*/,
    std::optional<float> /*speedOpt*/,
    std::string_view /*sessionId*/)>;

} // namespace nx::webrtc
