// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "webrtc_consumer.h"

#include <analytics/common/object_metadata.h>
#include <core/resource/camera_resource.h>
#include <nx/fusion/serialization/ubjson.h>
#include <nx/reflect/json.h>
#include <nx/reflect/json/serializer.h>
#include <nx/utils/log/log.h>

#include "webrtc_codecs.h"
#include "webrtc_session.h"
#include "webrtc_streamer.h"

namespace nx::webrtc {

const int kMediaQueueSize = 512;

namespace {

struct CannotDecryptMedia
{
    nx::Uuid streamId;
    nx::Uuid deviceId;
    std::chrono::milliseconds timestampMs{};
};
NX_REFLECTION_INSTRUMENT(CannotDecryptMedia, (streamId)(deviceId)(timestampMs))
NX_REFLECTION_TAG_TYPE(CannotDecryptMedia, jsonSerializeChronoDurationAsNumber)

// Leaves room for a VPN or other tunnel: fragmented RTP over UDP cannot be reassembled.
constexpr int kWebrtcMtu = 1300;

// The SRTP encoder of `track` for `parameters`; null if there is none.
QnUniversalRtpEncoderPtr makeRtpEncoder(AVCodecParameters* parameters, const Track& track)
{
    QnUniversalRtpEncoder::Config config;
    config.absoluteRtcpTimestamps = true;
    config.addOnvifHeaderExtension = false;
    config.useMultipleSdpPayloadTypes = false;
    config.useRtcpNack = true;
    // Sends the parameter sets in-band, the offer carries none, see offeredMediaSdp().
    config.webRtcMode = true;
    // A payload type of its own lets the codec share an m-line with the others.
    config.payloadType = rtpPayloadType(parameters->codec_id);

    auto encoder = std::make_unique<QnUniversalRtpEncoder>(config, nullptr);
    encoder->setSsrc(track.ssrc);
    encoder->setCName(track.cname);
    encoder->setMtu(kWebrtcMtu);
    if (!encoder->open(parameters))
        return nullptr;

    return encoder;
}

} // namespace

Consumer::Consumer(Session* session):
    m_mediaQueue(kMediaQueueSize),
    m_pollable(session->aioThread()),
    m_session(session),
    m_sessionId(session->id())
{
}

Consumer::~Consumer()
{
    m_pollable.executeInAioThreadSync([this]() { stopUnsafe(); });
}

bool Consumer::canAcceptData() const
{
    return m_mediaQueue.size() < kMediaQueueSize;
}

void Consumer::forgetStream(nx::Uuid streamId)
{
    m_mediaQueue.clearDataFor(streamId);
    m_lastReportedTimestampUs.erase(streamId);
    m_undecryptableTimestampsUs.erase(streamId);
}

void Consumer::stopStream(nx::Uuid streamId, StreamStatus status)
{
    // Never inline: a provider calls this under its own locks, which suspend() takes again, see
    // CameraDataProvider::updateTranscoding().
    m_pollable.post([this, streamId, status]() { stopStreamUnsafe(streamId, status); });
}

void Consumer::stopStreamUnsafe(nx::Uuid streamId, StreamStatus status)
{
    NX_DEBUG(this, "Stop stream %1 with status %2", streamId, (int) status);
    if (auto provider = m_session->provider(streamId))
        provider->suspend();
    forgetStream(streamId);
    if (m_streamer)
        m_streamer->handleStreamStatus(streamId, status);
}

void Consumer::startStream(Streamer* streamer)
{
    // NOTE: m_pollable is not rebound to the ICE thread here. It stays in the session thread for
    // the whole lifetime of the consumer, see Session::aioThread(). Every Ice method used from
    // this thread (writeBatch(), writePacket()) is thread-safe and
    // hops to the socket thread on its own, so nothing needs the two to match.

    // A previous ICE may have stopped this consumer before losing the session. This reset must
    // stay synchronous: posted, it could run after a stop issued by this same ICE has raised the
    // flag and queued its cleanup, and that cleanup would then skip itself.
    m_needStop = false;
    // m_streamer is read in the session thread, which is not this one for IceTcp.
    runInMuxingThread([this, streamer]() { m_streamer = streamer; });
}

void Consumer::stopUnsafe()
{
    m_needStop = true;

    // Called from the ICE thread, which is the session thread for every ICE but IceTcp.
    m_pollable.dispatch(
        [this]()
        {
            if (!m_needStop)
                return; //< Another ICE has locked the session and restarted the stream meanwhile.
            m_pollable.pleaseStopSync();
        });
}

void Consumer::startProvidersIfNeeded()
{
    if (!m_streamer)
        return; //< It is not started yet.
    runInMuxingThread(
        [this]()
        {
            for (auto& provider: m_session->allProviders())
            {
                if (!provider->isStarted())
                {
                    m_undecryptableTimestampsUs.erase(provider->streamId());
                    provider->play(provider->getPosition());
                }
            }
        });
}

void Consumer::forStreams(nx::Uuid streamId,
    StatusHandler handler,
    std::function<bool(AbstractCameraDataProvider&)> action)
{
    runInMuxingThread(
        [this, streamId, handler = std::move(handler), action = std::move(action)]()
        {
            const auto apply = [&](nx::Uuid id, const AbstractCameraDataProviderPtr& provider)
            {
                handler(id,
                    provider && action(*provider) ? StreamStatus::success : StreamStatus::nodata);
            };

            if (!streamId.isNull())
            {
                apply(streamId, m_session->provider(streamId));
                return;
            }
            for (const auto& provider: m_session->allProviders())
                apply(provider->streamId(), provider);
        });
}

void Consumer::seek(nx::Uuid streamId, int64_t timestampUs, StatusHandler handler)
{
    runInMuxingThread(
        [this, handler, streamId, timestampUs]()
        {
            auto doSeek = [this, timestampUs](nx::Uuid id, auto provider, auto handler)
            {
                if (provider && m_seekGuard && !m_seekGuard(provider->resource(), timestampUs))
                {
                    NX_DEBUG(this, "No right to seek stream %1 to %2", id, timestampUs);
                    handler(id, StreamStatus::forbidden);
                    return;
                }

                auto status = provider && provider->play(timestampUs) ? StreamStatus::success
                                                                      : StreamStatus::nodata;
                handler(id, status);
            };

            if (!streamId.isNull())
            {
                m_undecryptableTimestampsUs.erase(streamId);
                doSeek(streamId, m_session->provider(streamId), handler);
            }
            else
            {
                m_undecryptableTimestampsUs.clear();
                for (const auto& provider: m_session->allProviders())
                    doSeek(provider->streamId(), provider, handler);
            }
        });
}

void Consumer::changeQuality(
    nx::Uuid streamId, nx::vms::api::StreamIndex stream, StatusHandler handler)
{
    forStreams(streamId,
        std::move(handler),
        [stream](AbstractCameraDataProvider& provider) { return provider.changeQuality(stream); });
}

void Consumer::pause(nx::Uuid streamId, StatusHandler handler)
{
    forStreams(streamId,
        std::move(handler),
        [](AbstractCameraDataProvider& provider) { return provider.pause(); });
}

void Consumer::resume(nx::Uuid streamId, StatusHandler handler)
{
    forStreams(streamId,
        std::move(handler),
        [](AbstractCameraDataProvider& provider) { return provider.resume(); });
}

void Consumer::nextFrame(nx::Uuid streamId, StatusHandler handler)
{
    forStreams(streamId,
        std::move(handler),
        [](AbstractCameraDataProvider& provider) { return provider.nextFrame(); });
}

void Consumer::setSpeed(nx::Uuid streamId, float speed, StatusHandler handler)
{
    forStreams(streamId,
        std::move(handler),
        [speed](AbstractCameraDataProvider& provider) { return provider.setSpeed(speed); });
}

void Consumer::handleSrtp(std::vector<uint8_t> buffer)
{
    runInMuxingThread(
        [this, buffer = std::move(buffer)]() mutable
        {
            using namespace nx::rtp;
            if (buffer.size() < kRtcpHeaderSize)
            {
                NX_DEBUG(this, "Got invalid RTP packet with size %1", buffer.size());
                return;
            }
            auto rtpHeader = (RtpHeader*)(buffer.data());
            if (rtpHeader->isRtcp())
            {
                handleRtcp(buffer.data(), buffer.size());
            }
            else
            {
                NX_VERBOSE(this, "Got unexpected RTP packet from peer");
                // TODO Handle incoming RTP packet.
            }
        });
}

void Consumer::handleRtcp(uint8_t* data, int size)
{
    // Should decrypt packet first, due to 'ssrc' field is in encrypted part of packet.
    auto decryptor = m_decryptor.get();
    const auto decryptResult =
        decryptor ? decryptor->decryptPacket(data, &size) : rtsp::SrtpDecryptor::Result::success;
    if (decryptResult != rtsp::SrtpDecryptor::Result::success)
    {
        if (decryptResult == rtsp::SrtpDecryptor::Result::packetRejected)
            NX_VERBOSE(this, "Discard rejected SRTCP packet");
        else
            NX_WARNING(this, "Failed to decrypt SRTCP packet");
        return;
    }

    // Several RTCP packets can be glued into one lower level packet.
    while (size >= nx::rtp::kRtcpHeaderSize)
    {
        uint16_t length;
        memcpy(&length, data + 2, sizeof(length));
        length = ntohs(length);
        // length of the RTCP packet in 32-bit words minus one,
        // including the header and any padding.
        int packetLength = std::min((length + 1) * 4, size);
        const Track* track = m_session->tracks()->track(nx::rtp::getRtcpSsrc(data, size));
        if (track && track->encoder)
        {
            track->encoder->setRtcpPacket(data, packetLength);
            nx::utils::ByteArray buffer;
            while (track->encoder->getNextNackPacket(buffer))
            {
                m_streamer->ice()->writePacket(buffer.data(), buffer.size(), /*foreground*/ false);
                buffer.clear();
            }
        }
        size -= packetLength;
        data += packetLength;
    }
}

void Consumer::onDataSent(bool success)
{
    // Should be posted to avoid deadlock due to recursion.
    if (success)
        m_pollable.post([this]()
        {
            m_sendInProgress = false;
            processNextData();
        });
    else
        m_streamer->ice()->stopUnsafe();
}

void Consumer::sendMetadata(nx::Uuid streamId, const QnConstCompressedMetadataPtr& metadata)
{
    const QByteArray ref = QByteArray::fromRawData(metadata->data(), metadata->dataSize());
    const auto packet = QnUbjson::deserialized<nx::common::metadata::ObjectMetadataPacket>(ref);
    nx::reflect::json::SerializationContext ctx;
    ctx.composer.startObject();
    // The packet names its Device, but a Device may stream more than once, see
    // Streamer::sendTimestamp().
    ctx.composer.writeAttributeName("streamId");
    ctx.composer.writeString(streamId.toSimpleStdString());
    ctx.composer.writeAttributeName("metadata");
    nx::reflect::json::serialize(&ctx, packet);
    ctx.composer.endObject(2);
    m_streamer->ice()->writeDataChannelString(ctx.composer.take());
}

void Consumer::sendCannotDecryptMedia(
    nx::Uuid streamId, const QnConstCompressedMetadataPtr& metadata)
{
    // Report each packet once, see m_undecryptableTimestampsUs.
    const auto [reported, isNew] =
        m_undecryptableTimestampsUs.try_emplace(streamId, metadata->timestamp);
    if (!isNew && reported->second == metadata->timestamp)
        return;

    reported->second = metadata->timestamp;
    const auto provider = m_session->provider(streamId);
    nx::reflect::json::SerializationContext ctx;
    ctx.flags = 0; //< Device id without braces, as in the other messages.
    ctx.composer.startObject();
    ctx.composer.writeAttributeName("cannotDecryptMedia");
    nx::reflect::json::serialize(&ctx,
        CannotDecryptMedia{.streamId = streamId,
            .deviceId = provider ? provider->resource()->getId() : nx::Uuid(),
            .timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::microseconds(metadata->timestamp))});
    ctx.composer.endObject(1);
    m_streamer->ice()->writeDataChannelString(ctx.composer.take());
}

void Consumer::reportTimestamp(nx::Uuid streamId,
    const QnConstAbstractMediaDataPtr& media,
    const QnUniversalRtpEncoder& rtpEncoder)
{
    // The client matches the RTP timestamp against the video it shows, so audio reports one only
    // for a stream without video.
    if (media->dataType != QnAbstractMediaData::VIDEO && m_session->tracks()->videoTrack(streamId))
    {
        return;
    }
    const auto timestamps = rtpEncoder.getLastTimestamps();
    auto& lastReportedUs =
        m_lastReportedTimestampUs.try_emplace(streamId, AV_NOPTS_VALUE).first->second;
    if (lastReportedUs != AV_NOPTS_VALUE
        && std::abs(timestamps.ntpTimestamp - lastReportedUs)
            <= m_sendTimestampInterval.count() * 1000)
    {
        return;
    }
    lastReportedUs = timestamps.ntpTimestamp;
    m_streamer->sendTimestamp(streamId, timestamps.ntpTimestamp, timestamps.rtpTimestamp);
}

void Consumer::processNextData()
{
    while (!m_needStop)
    {
        auto [streamId, media] = m_mediaQueue.popEntry(false /*blocked*/);
        if (!media)
            break;

        NX_VERBOSE(this, "Process data: %1", media);

        // Send metadata via datachannel.
        const auto metadata = std::dynamic_pointer_cast<const QnCompressedMetadata>(media);
        if (metadata && metadata->metadataType == MetadataType::ObjectDetection)
        {
            sendMetadata(streamId, metadata);
            continue;
        }

        if (metadata && metadata->metadataType == MetadataType::MediaStreamEvent)
        {
            if (metadata->toMediaEventPacket().code != nx::media::StreamEvent::cannotDecryptMedia)
                continue;

            sendCannotDecryptMedia(streamId, metadata);
            continue;
        }

        const auto encoder = encoderFor(streamId, media);
        if (!encoder)
        {
            NX_WARNING(this,
                "Stream %1 sends %2 in a codec that cannot be sent to the client, stop it",
                streamId,
                media->dataType);
            // Its queued packets are dropped with it; those of the other streams go on, as
            // nothing may come to send them later.
            stopStreamUnsafe(streamId, encoder.error());
            continue;
        }

        m_lastTimestampMs = media->timestamp / 1000;
        QnUniversalRtpEncoder* const rtpEncoder = *encoder;
        if (!rtpEncoder)
        {
            NX_VERBOSE(this, "Skip data: %1", media);
            continue;
        }

        rtpEncoder->setDataPacket(media);

        nx::utils::ByteArray buffer;
        std::deque<nx::Buffer> mediaBuffers;
        while (!m_needStop && rtpEncoder->getNextPacket(buffer))
        {
            mediaBuffers.emplace_back(buffer.data(), buffer.size());
            buffer.clear();
        }

        reportTimestamp(streamId, media, *rtpEncoder);

        if (!mediaBuffers.empty())
        {
            // If the ice send buffer is empty, we send the data and start collecting the second chunk.
            // If the ice send buffer is busy, we stop collecting the data and wait for the send with
            // the ready chunk, it will be sent later in the callback onDataSent, so sending is not
            // wait for chunk collection.

            m_streamer->ice()->writeBatch(mediaBuffers);
            m_sendInProgress = true;
            break;
        }
    }
}

Track* Consumer::trackOf(nx::Uuid streamId, const QnConstAbstractMediaDataPtr& media) const
{
    if (streamId.isNull())
        return nullptr; //< The tracks of no stream are those of a recv session.
    if (media->dataType == QnAbstractMediaData::VIDEO)
        return m_session->tracks()->videoTrack(streamId);
    if (media->dataType == QnAbstractMediaData::AUDIO)
        return m_session->tracks()->audioTrack(streamId);
    return nullptr;
}

std::expected<QnUniversalRtpEncoder*, Consumer::StreamStatus> Consumer::encoderFor(
    nx::Uuid streamId, const QnConstAbstractMediaDataPtr& media)
{
    // Nothing is sent for a track the client did not take, or that lost its stream.
    Track* track = trackOf(streamId, media);
    if (!track || track->offerState != TrackState::active)
        return nullptr;

    // An encoder built before the answer may be for a codec the answer left out: the Device is
    // stopped then, but a seek or play starts it again, so it goes through switchCodec(), which
    // refuses it, see Session::processSdpAnswer().
    if (track->encoder && track->encoder->sourceCodec() == media->compressionType
        && (track->negotiatedPayloadTypes.empty()
            || track->negotiatedPayloadTypes.contains(track->payloadType)))
    {
        return track->encoder.get();
    }

    if (!media->context)
    {
        NX_VERBOSE(this, "No codec parameters to build an encoder from: %1", media);
        return nullptr;
    }

    if (!switchCodec(track, media))
        return std::unexpected(StreamStatus::codecNotSupported);

    return track->encoder.get();
}

bool Consumer::switchCodec(Track* track, const QnConstAbstractMediaDataPtr& media)
{
    const auto codec = media->compressionType;

    if (!isCodecSupported(track->trackType, codec))
    {
        NX_DEBUG(
            this, "Codec %1 of stream %2 can't be delivered via SRTP", codec, track->streamId);
        return false;
    }

    // Before the answer any offered codec goes; Session::processSdpAnswer() checks it then.
    if (!track->negotiatedPayloadTypes.empty()
        && !track->negotiatedPayloadTypes.contains(*rtpPayloadType(codec)))
    {
        NX_DEBUG(this,
            "The client took no payload type for codec %1 of stream %2",
            codec,
            track->streamId);
        return false;
    }

    auto encoder = makeRtpEncoder(media->context->getAvCodecParameters(), *track);
    if (!encoder)
    {
        NX_DEBUG(
            this, "Can't create an encoder for codec %1 of stream %2", codec, track->streamId);
        return false;
    }

    // Go on with the stream of the old encoder: the receiver sees only the payload type change.
    if (m_encryptionData)
        encoder->setSrtpEncryptionData(*m_encryptionData);
    if (track->encoder)
        encoder->restoreContinuity(track->encoder->takeContinuity());

    track->payloadType = encoder->payloadType();
    track->encoder = std::move(encoder);

    NX_DEBUG(this,
        "Stream %1 streams codec %2 on track %3, payload type %4, ssrc %5",
        track->streamId,
        codec,
        track->mid,
        track->payloadType,
        track->ssrc);
    return true;
}

void Consumer::setSrtpEncryptionData(const rtsp::EncryptionData& data)
{
    m_encryptionData = data;
    m_decryptor = std::make_unique<rtsp::SrtpDecryptor>();
    if (!m_decryptor->init(data.client))
        m_decryptor.reset();
    for (const auto& [_, track]: m_session->tracks()->tracks())
    {
        if (track->encoder)
            track->encoder->setSrtpEncryptionData(data);
    }
}

void Consumer::runInMuxingThread(std::function<void()>&& func)
{
    m_pollable.dispatch(std::move(func));
}

void Consumer::putData(nx::Uuid streamId, const QnConstAbstractMediaDataPtr& data)
{
    m_pollable.post(
        [this, streamId, data]()
        {
            m_mediaQueue.putData(data, streamId);
            if (!m_sendInProgress)
                processNextData();
        });
}

void Consumer::setSendTimestampInterval(std::chrono::milliseconds interval)
{
    m_sendTimestampInterval = interval;
}

std::string Consumer::idForToStringFromPtr() const
{
    return m_sessionId;
}

} // namespace nx::webrtc
