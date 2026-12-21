// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <atomic>
#include <future>
#include <map>
#include <ranges>
#include <string_view>
#include <thread>

#include <gtest/gtest.h>

#include <nx/network/socket_global.h>
#include <nx/network/ssl/context.h>
#include <nx/utils/timer_manager.h>
#include <nx/vms/common/test_support/test_context.h>
#include <nx/webrtc/webrtc_codecs.h>
#include <nx/webrtc/webrtc_dtls.h>
#include <nx/webrtc/webrtc_ice.h>
#include <nx/webrtc/webrtc_session.h>
#include <nx/webrtc/webrtc_session_pool.h>
#include <nx/webrtc/webrtc_streamer.h>

namespace nx::webrtc::test {
namespace {

using namespace std::literals;

CodecParametersConstPtr makeVideoParameters(AVCodecID codec)
{
    AVCodecParameters* parameters = avcodec_parameters_alloc();
    parameters->codec_type = AVMEDIA_TYPE_VIDEO;
    parameters->codec_id = codec;
    parameters->width = 640;
    parameters->height = 480;
    const auto result = std::make_shared<const CodecParameters>(parameters);
    avcodec_parameters_free(&parameters);
    return result;
}

CodecParametersConstPtr makeAudioParameters(AVCodecID codec)
{
    AVCodecParameters* parameters = avcodec_parameters_alloc();
    parameters->codec_type = AVMEDIA_TYPE_AUDIO;
    parameters->codec_id = codec;
    parameters->sample_rate = 8000;
    av_channel_layout_default(&parameters->ch_layout, 1);
    const auto result = std::make_shared<const CodecParameters>(parameters);
    avcodec_parameters_free(&parameters);
    return result;
}

// A Device with a video codec, and an audio one when `audioCodec` is given, but no frames. It
// streams its codecs as they are: transcoding is up to the real one. The delivery requirements it
// gets are written to `requirements`, which outlives it.
class Device: public AbstractCameraDataProvider
{
public:
    Device(QnVirtualCameraResourcePtr camera,
        std::optional<DeliveryRequirements>* requirements,
        AVCodecID codec,
        AVCodecID audioCodec = AV_CODEC_ID_NONE):
        m_camera(std::move(camera)),
        m_requirements(requirements),
        m_video(makeVideoParameters(codec)),
        m_audio(audioCodec == AV_CODEC_ID_NONE ? nullptr : makeAudioParameters(audioCodec))
    {
    }

    // What a camera changing codec mid-stream does to the media the session reads from here.
    void setVideoCodec(AVCodecID codec) { m_video = makeVideoParameters(codec); }
    void setAudioCodec(AVCodecID codec) { m_audio = makeAudioParameters(codec); }

    bool canAcceptData() const override { return true; }
    void putData(const QnAbstractDataPacketPtr&) override {}
    void clearUnprocessedData() override {}

    bool isStarted() const override { return false; }
    void setDeliveryRequirements(DeliveryRequirements requirements) override
    {
        *m_requirements = std::move(requirements);
    }
    bool hasVideo() const override { return m_video != nullptr; }
    bool hasAudio() const override { return m_audio != nullptr; }

    // The parameters of what the Device streams now.
    CodecParametersConstPtr videoParameters() const { return m_video; }
    CodecParametersConstPtr audioParameters() const { return m_audio; }
    void setStreamDataFilter(nx::vms::api::StreamDataFilters) override {}
    QnVirtualCameraResourcePtr resource() override { return m_camera; }

    bool isLiveMode() const override { return true; }
    bool paused() const override { return false; }
    bool play(int64_t positionUs) override
    {
        m_playedUs = positionUs;
        return true;
    }
    // Where the last play() put it; nullopt if it was never told to play.
    std::optional<int64_t> playedUs() const { return m_playedUs; }
    bool changeQuality(nx::vms::api::StreamIndex) override { return true; }
    bool pause() override { return true; }
    bool resume() override { return true; }
    bool nextFrame() override { return true; }
    bool setSpeed(float speed) override
    {
        m_speed = speed;
        return true;
    }
    // The last speed set; nullopt if none was.
    std::optional<float> speed() const { return m_speed; }
    void stop() override {}
    void suspend() override { m_suspended = true; }
    bool suspended() const { return m_suspended; }

private:
    const QnVirtualCameraResourcePtr m_camera;
    std::optional<DeliveryRequirements>* const m_requirements;
    CodecParametersConstPtr m_video;
    CodecParametersConstPtr m_audio;
    std::atomic<bool> m_suspended = false;
    std::optional<int64_t> m_playedUs;
    std::optional<float> m_speed;
};

// The space-separated values of every SDP line starting with `prefix`, in order.
std::vector<std::string> valuesOf(std::string_view sdp, std::string_view prefix)
{
    std::vector<std::string> result;
    for (const auto line: sdp | std::views::split("\r\n"sv))
    {
        const std::string_view text(line.begin(), line.end());
        if (!text.starts_with(prefix))
            continue;
        for (const auto value: text.substr(prefix.size()) | std::views::split(' '))
            result.emplace_back(value.begin(), value.end());
    }
    return result;
}

// The media description of `mid`: its m= line and everything up to the next one.
std::string mediaSectionOf(std::string_view sdp, const std::string& mid)
{
    std::string section;
    bool found = false;
    for (const auto line: sdp | std::views::split("\r\n"sv))
    {
        const std::string_view text(line.begin(), line.end());
        if (text.starts_with("m="))
        {
            if (found)
                break;
            section.clear();
        }
        section += std::string(text) + "\r\n";
        found = found || text == "a=mid:" + mid;
    }
    return found ? section : std::string();
}

// Of the right shape, and that is all processSdpAnswer() asks of it: it is not checked against
// a certificate.
constexpr auto kFingerprint =
    "a=fingerprint:sha-256 "
    "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:"
    "10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F";

// An answer that carries every m-line of `mids` but takes only those of `bundledMids`, with the
// format list `formats` gives for a mid, if any. Nothing but the BUNDLE group, the a=mid lines
// and those formats is read out of an answer, see SdpParseResult::parse(), so the m-lines here
// say nothing else about themselves.
std::string makeAnswer(const std::vector<std::string>& mids,
    const std::vector<std::string>& bundledMids,
    const std::map<std::string, std::string>& formats = {})
{
    std::string answer = "v=0\r\no=- 0 0 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\n";
    answer += std::string(kFingerprint) + "\r\n";

    answer += "a=group:BUNDLE";
    for (const auto& mid: bundledMids)
        answer += " " + mid;
    answer += "\r\n";

    for (const auto& mid: mids)
    {
        const auto format = formats.find(mid);
        answer += "m=application 9 UDP/DTLS/SCTP "
            + (format == formats.end() ? "webrtc-datachannel"s : format->second)
            + "\r\na=mid:" + mid + "\r\n";
    }

    return answer;
}

// A Session that can be handed Devices `a` to `d`. `b` fails to initialize; `a`, `c` and `d`
// stream VP8, `d` with a G.711 audio track beside it.
/** An ICE which is never connected: enough to start a Streamer, which only keeps it. */
class UnconnectedIce: public Ice
{
public:
    UnconnectedIce(SessionPool* pool, nx::network::aio::AbstractAioThread* aioThread):
        Ice(pool, SessionConfig{}, aioThread)
    {
    }

    ~UnconnectedIce() override { m_pollable.pleaseStopSync(); }

    IceCandidate::Filter type() const override { return IceCandidate::Filter::UdpHost; }

protected:
    void asyncSendPacketUnsafe() override {}
    nx::network::SocketAddress iceRemoteAddress() const override { return {}; }
    nx::network::SocketAddress iceLocalAddress() const override { return {}; }
};

class WebRtcSession: public ::testing::Test
{
protected:
    virtual void SetUp() override
    {
        nx::network::ssl::Context::instance()->setDefaultCertificate(
            nx::network::ssl::makeCertificateAndKey({"Common Name", "US", "Organization"}));

        m_pool = std::make_unique<SessionPool>(m_context.systemContext(),
            &m_timerManager,
            m_transcodePolicy,
            /*defaultStunServers*/ std::vector<nx::network::SocketAddress>{});

        m_session = std::make_unique<Session>(
            m_context.systemContext(),
            m_pool.get(),
            [this](nx::Uuid id,
                std::optional<std::chrono::milliseconds>,
                nx::vms::api::StreamIndex,
                std::optional<float>,
                std::string_view) -> AbstractCameraDataProviderPtr
            {
                auto device = [&]
                {
                    if (m_b->getId() == id)
                        return std::shared_ptr<Device>();

                    if (m_d->getId() == id)
                    {
                        return std::make_shared<Device>(
                            m_d, &m_requirements, AV_CODEC_ID_VP8, m_audioCodec);
                    }

                    return std::make_shared<Device>(m_c->getId() == id ? m_c : m_a,
                        &m_requirements,
                        m_videoCodec,
                        AV_CODEC_ID_NONE);
                }();

                if (device)
                    m_lastDevice = device.get();
                return device;
            },
            Session::generateLocalUfrag(),
            nx::network::SocketAddress("127.0.0.1", 7001),
            SessionConfig{},
            /*stunServers*/ std::vector<nx::network::SocketAddress>{},
            Purpose::send,
            /*reader*/ nullptr);
        m_session->setTranscodingParams(
            /*transcodingParams*/ {}, //< Nothing forces transcoding; the codec decides.
            /*resolution*/ std::nullopt,
            /*resolutionWhenTranscoding*/ std::nullopt);
    }

    nx::network::SocketGlobals::InitGuard m_socketGlobals;
    nx::vms::common::test::Context m_context;
    nx::utils::TimerManager m_timerManager;
    // Set before SetUp(), see WebRtcSessionWithoutVideoTranscoding.
    QnFfmpegVideoTranscoder::TranscodePolicy m_transcodePolicy;
    std::unique_ptr<SessionPool> m_pool;
    const QnVirtualCameraResourcePtr m_a = QnResourcePoolTestHelper::createCamera();
    const QnVirtualCameraResourcePtr m_b = QnResourcePoolTestHelper::createCamera();
    const QnVirtualCameraResourcePtr m_c = QnResourcePoolTestHelper::createCamera();
    const QnVirtualCameraResourcePtr m_d = QnResourcePoolTestHelper::createCamera();
    // The codec of Devices `a` and `c`, to be set before the Device is created.
    AVCodecID m_videoCodec = AV_CODEC_ID_VP8;
    // The audio codec of Device `d`, set before it is created.
    AVCodecID m_audioCodec = AV_CODEC_ID_PCM_MULAW;
    // What the last Device was built with.
    std::optional<AbstractCameraDataProvider::DeliveryRequirements> m_requirements;
    // The last of them created, so that a test can change what its media carries. The session
    // owns it and outlives every use of this.
    Device* m_lastDevice = nullptr;
    std::unique_ptr<Session> m_session;

    // The stream of `camera` in the session, the last one added if there are several; null if
    // there is none.
    nx::Uuid streamOf(const QnVirtualCameraResourcePtr& camera) const
    {
        nx::Uuid result;
        for (const auto& [_, track]: m_session->tracks()->tracks())
        {
            if (const auto provider = m_session->provider(track->streamId);
                provider && provider->resource() == camera)
            {
                result = track->streamId;
            }
        }
        return result;
    }

    // A packet of what the Device of `streamId` puts out now.
    QnConstAbstractMediaDataPtr packetOf(nx::Uuid streamId, QnAbstractMediaData::DataType type)
    {
        const auto device = std::dynamic_pointer_cast<Device>(m_session->provider(streamId));
        QnAbstractMediaDataPtr packet;
        if (type == QnAbstractMediaData::VIDEO)
        {
            packet = std::make_shared<QnWritableCompressedVideoData>(
                /*capacity*/ 0, device->videoParameters());
        }
        else
        {
            packet = std::make_shared<QnWritableCompressedAudioData>(
                /*capacity*/ 0, device->audioParameters());
        }
        packet->compressionType = packet->context->getCodecId();
        return packet;
    }

    // The encoder of the `type` track of `streamId`, if the stream holds that track and the
    // track has one.
    const QnUniversalRtpEncoder* encoderOf(nx::Uuid streamId, TrackType type) const
    {
        const Track* track = type == TrackType::video
            ? m_session->tracks()->videoTrack(streamId)
            : m_session->tracks()->audioTrack(streamId);
        return track ? track->encoder.get() : nullptr;
    }

    // What such a packet does to its track, see Consumer::processNextData().
    bool deliverPacket(nx::Uuid streamId, QnAbstractMediaData::DataType type)
    {
        const auto encoder = m_session->consumer()->encoderFor(streamId, packetOf(streamId, type));
        return encoder && *encoder;
    }
};

// Given: a Device added before the ICE is up, which is how every Session starts.
// When: the streaming starts.
// Expect: the Device is told to play. Its stream is not named by the id of the Device, which
//     would find no stream, and the Device would never play.
TEST_F(WebRtcSession, DeviceAddedBeforeTheStreamingPlaysOnceItStarts)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    Device* const device = m_lastDevice;

    UnconnectedIce ice(m_pool.get(), m_session->aioThread());
    const Dtls dtls(m_session->id(), m_session->getPem());
    Streamer streamer(m_session.get());
    ASSERT_TRUE(streamer.start(ice, dtls));

    // Read in the session thread, after what start() has posted there.
    std::promise<std::optional<int64_t>> played;
    m_session->consumer()->runInMuxingThread([&]() { played.set_value(device->playedUs()); });
    EXPECT_TRUE(played.get_future().get());

    streamer.stop();
}

// Given: the Device that was streaming is removed.
// When: the next offer is built.
// Expect: its m-line stays in the offer, rejected, since an offer may gain m-lines but cannot
//     lose or reorder the ones the client has already accepted.
TEST_F(WebRtcSession, DeviceRemoved)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_session->removeProvider(streamOf(m_a)));

    const std::string offer = m_session->constructSdp();
    EXPECT_EQ(valuesOf(offer, "a=mid:"), (std::vector<std::string>{"128", "0"})) << offer;
    EXPECT_NE(offer.find("\r\nm=video 0 "), std::string::npos) << offer;
    EXPECT_EQ(valuesOf(offer, "a=group:BUNDLE "), (std::vector<std::string>{"128"})) << offer;
}

// Given: Device A was removed, freeing its m-line (mid 0), and Device B, which could take that
//     m-line, fails to initialize.
// When: the next offer is built.
// Expect: the m-line is offered as rejected again, and the BUNDLE group names only m-lines the
//     offer carries -- a mid in the group with no m-line of its own makes
//     setRemoteDescription() reject the offer, and the whole session is over.
TEST_F(WebRtcSession, DeviceFailingOnRecycledMid)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_session->removeProvider(streamOf(m_a)));
    ASSERT_FALSE(m_session->createProvider(m_b->getId(), std::nullopt, {}, std::nullopt));

    const std::string offer = m_session->constructSdp();
    const auto mids = valuesOf(offer, "a=mid:");
    ASSERT_EQ(mids.size(), 2u) << offer; //< no m-line was added for B
    EXPECT_EQ(mids.front(), "128") << offer;
    EXPECT_NE(offer.find("\r\nm=video 0 "), std::string::npos) << offer;

    for (const auto& bundled: valuesOf(offer, "a=group:BUNDLE "))
        EXPECT_NE(std::ranges::find(mids, bundled), mids.end()) << bundled << "\n" << offer;
}

// Given: the client takes the only track offered.
// When: the answer is applied.
// Expect: the session goes on.
TEST_F(WebRtcSession, ClientTakesTheTrack)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));

    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_EQ(mids, (std::vector<std::string>{"128", "0"}));
    EXPECT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, mids)));
}

// Given: the client takes the data channel but refuses the only media track, as it does when it
//     cannot decode the codec offered.
// When: the answer is applied.
// Expect: the session ends. There is no second offer to try, and nothing is ever going to be
//     played, so the client should not be left waiting out the keep-alive.
TEST_F(WebRtcSession, ClientTakesNoTrack)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));

    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    EXPECT_FALSE(m_session->processSdpAnswer(makeAnswer(mids, {"128"})));
}

// Given: the only Device was removed, so the offer that follows holds no active track at all.
// When: the client answers it.
// Expect: the session goes on. Nothing was offered, so nothing was refused, and the client is
//     free to add another Device next.
TEST_F(WebRtcSession, AnswerToAnOfferWithoutTracks)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_session->removeProvider(streamOf(m_a)));

    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    EXPECT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, {"128"})));
}

// Given: the Device that was streaming is removed.
// When: whatever it left behind is looked for.
// Expect: its encoder is gone with it, though its m-line stays. Left in place, the encoder would
//     answer the RTCP sent to the ssrc of an m-line the Device no longer holds.
TEST_F(WebRtcSession, RemovedDeviceLeavesNoEncoder)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));
    const Track* track = m_session->tracks()->videoTrack(streamOf(m_a));
    ASSERT_TRUE(track);
    ASSERT_TRUE(track->encoder);

    ASSERT_TRUE(m_session->removeProvider(streamOf(m_a)));
    EXPECT_FALSE(track->encoder);
}

// Given: a Device is added while the client is still answering the offer sent before it, so the
//     offer that announces the new Device goes out before that answer arrives.
// When: the answer to the earlier offer is applied, knowing nothing of the new m-line.
// Expect: the Device added in between keeps streaming. An answer says nothing of m-lines that
//     were not in the offer it answers, and reading that silence as a refusal would drop a
//     Device the client has not been asked about yet.
TEST_F(WebRtcSession, AnswerToAnEarlierOffer)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    const auto offered = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_EQ(offered, (std::vector<std::string>{"128", "0"}));

    ASSERT_TRUE(m_session->createProvider(m_c->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_EQ(valuesOf(m_session->constructSdp(), "a=mid:"),
        (std::vector<std::string>{"128", "0", "1"}));

    EXPECT_TRUE(m_session->processSdpAnswer(makeAnswer(offered, offered)));
    EXPECT_TRUE(m_session->tracks()->videoTrack(streamOf(m_c)));
}

// Given: a Device that is already streaming.
// When: it is added once more, to play another position of its archive.
// Expect: it is a second stream, with an m-line and a MediaStream of its own: the client tells
//     the two apart by the msid, and the session by the stream id.
TEST_F(WebRtcSession, DeviceAddedTwiceStreamsTwice)
{
    const auto first =
        m_session->createProvider(m_a->getId(), std::chrono::milliseconds(1000), {}, std::nullopt);
    ASSERT_TRUE(first);
    const auto second =
        m_session->createProvider(m_a->getId(), std::chrono::milliseconds(2000), {}, std::nullopt);
    ASSERT_TRUE(second);
    ASSERT_NE(first->streamId(), second->streamId());
    EXPECT_EQ(m_session->provider(first->streamId()), first);
    EXPECT_EQ(m_session->provider(second->streamId()), second);

    const std::string offer = m_session->constructSdp();
    EXPECT_EQ(valuesOf(offer, "a=mid:"), (std::vector<std::string>{"128", "0", "1"})) << offer;
    const auto msids = valuesOf(offer, "a=msid:");
    ASSERT_EQ(msids.size(), 4u) << offer; //< a MediaStream id and a track id of each m-line
    EXPECT_EQ(msids[0], first->streamId().toSimpleStdString()) << offer;
    EXPECT_EQ(msids[2], second->streamId().toSimpleStdString()) << offer;

    // A packet goes to the track of its own stream, though both carry the same Device.
    const Track* firstTrack = m_session->tracks()->videoTrack(first->streamId());
    const Track* secondTrack = m_session->tracks()->videoTrack(second->streamId());
    ASSERT_TRUE(firstTrack && secondTrack);
    ASSERT_NE(firstTrack, secondTrack);
    ASSERT_TRUE(deliverPacket(second->streamId(), QnAbstractMediaData::VIDEO));
    EXPECT_FALSE(firstTrack->encoder);
    EXPECT_TRUE(secondTrack->encoder);
}

// Given: a Device streamed twice.
// When: one of the streams is sought, the other one slowed down, then the first one removed.
// Expect: each command reaches its own stream only, and only the m-line of the removed one is
//     freed: the other one plays on.
TEST_F(WebRtcSession, StreamsOfOneDeviceAreControlledApart)
{
    const auto first = std::dynamic_pointer_cast<Device>(
        m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    const auto second = std::dynamic_pointer_cast<Device>(
        m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(first && second);

    std::promise<Consumer::StreamStatus> sought;
    m_session->consumer()->seek(second->streamId(),
        /*timestampUs*/ 5'000'000,
        [&](nx::Uuid streamId, Consumer::StreamStatus status)
        {
            EXPECT_EQ(streamId, second->streamId());
            sought.set_value(status);
        });
    EXPECT_EQ(sought.get_future().get(), Consumer::StreamStatus::success);
    EXPECT_EQ(second->playedUs(), 5'000'000);
    EXPECT_FALSE(first->playedUs());

    std::promise<Consumer::StreamStatus> slowed;
    m_session->consumer()->setSpeed(first->streamId(),
        /*speed*/ 0.5f,
        [&](nx::Uuid streamId, Consumer::StreamStatus status)
        {
            EXPECT_EQ(streamId, first->streamId());
            slowed.set_value(status);
        });
    EXPECT_EQ(slowed.get_future().get(), Consumer::StreamStatus::success);
    EXPECT_EQ(first->speed(), 0.5f);
    EXPECT_FALSE(second->speed());

    ASSERT_TRUE(m_session->removeProvider(second->streamId()));
    EXPECT_FALSE(m_session->tracks()->videoTrack(second->streamId()));
    EXPECT_TRUE(m_session->tracks()->videoTrack(first->streamId()));
    EXPECT_EQ(m_session->provider(first->streamId()), first);
}

// Given: the Device of the first m-line is removed, which offers that m-line as rejected, and
//     another Device is added and takes it over.
// When: the next offer is built.
// Expect: the m-line keeps its place in the offer, and carries a mid the client has not seen
//     before. A rejected m-line stops the transceiver behind it for good, so offering it again
//     under the mid it used to have would tie the new Device to a dead transceiver (RFC 8829
//     section 5.2.2).
TEST_F(WebRtcSession, RecycledMLineGetsANewMid)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_EQ(
        valuesOf(m_session->constructSdp(), "a=mid:"), (std::vector<std::string>{"128", "0"}));

    ASSERT_TRUE(m_session->removeProvider(streamOf(m_a)));
    ASSERT_TRUE(m_session->createProvider(m_c->getId(), std::nullopt, {}, std::nullopt));

    const std::string offer = m_session->constructSdp();
    const auto mids = valuesOf(offer, "a=mid:");
    ASSERT_EQ(mids.size(), 2u) << offer; //< the m-line was taken over, not added to
    EXPECT_NE(mids.back(), "0") << offer;
    EXPECT_EQ(valuesOf(offer, "a=group:BUNDLE "), (std::vector<std::string>{"128", mids.back()}))
        << offer;
}

// Given: the client takes the video track of a Device but refuses its audio one, as it does when
//     it cannot decode the audio codec offered.
// When: the next offer is built.
// Expect: the m-line the client refused is offered rejected, port 0 and out of the BUNDLE group,
//     while the Device goes on streaming its video. The client answered that m-line with port 0
//     and left its mid out of its own BUNDLE group, which stops the transceiver behind it for
//     good, so offering it as a live, bundled m-line again is what RFC 8829 section 5.2.2
//     forbids -- and the client is free to reject the whole offer over it, taking the video down
//     with it.
TEST_F(WebRtcSession, RefusedTrackIsRetired)
{
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));
    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_EQ(mids, (std::vector<std::string>{"128", "0", "1"})); //< data channel, video, audio
    ASSERT_TRUE(deliverPacket(streamOf(m_d), QnAbstractMediaData::VIDEO));
    ASSERT_TRUE(deliverPacket(streamOf(m_d), QnAbstractMediaData::AUDIO));
    const Track* audio = m_session->tracks()->audioTrack(streamOf(m_d));
    ASSERT_TRUE(audio);
    ASSERT_TRUE(audio->encoder);

    ASSERT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, {"0", "128"})));

    const std::string offer = m_session->constructSdp();
    EXPECT_EQ(valuesOf(offer, "a=mid:"), mids) << offer; //< the client has seen it, it stays
    EXPECT_NE(offer.find("\r\nm=audio 0 "), std::string::npos) << offer;
    EXPECT_EQ(valuesOf(offer, "a=group:BUNDLE "), (std::vector<std::string>{"128", "0"})) << offer;
    EXPECT_FALSE(audio->encoder);
    EXPECT_NE(encoderOf(streamOf(m_d), TrackType::video), nullptr);
}

// Given: the client refused the audio m-line of a Device, and another Device is added, which is
//     what sends the next offer.
// When: that offer is built.
// Expect: the refused m-line is still offered rejected. It is every later offer that has to keep
//     saying so, not just the one right after the answer, and an offer that revives it is one
//     the client may reject whole -- taking down the Device it is adding and the one streaming.
TEST_F(WebRtcSession, RefusedTrackStaysRetiredInLaterOffers)
{
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));
    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_EQ(mids, (std::vector<std::string>{"128", "0", "1"}));
    ASSERT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, {"0", "128"})));

    ASSERT_TRUE(m_session->createProvider(m_c->getId(), std::nullopt, {}, std::nullopt));

    const std::string offer = m_session->constructSdp();
    EXPECT_EQ(valuesOf(offer, "a=mid:"), (std::vector<std::string>{"128", "0", "1", "2"}))
        << offer;
    EXPECT_NE(offer.find("\r\nm=audio 0 "), std::string::npos) << offer;
    EXPECT_EQ(valuesOf(offer, "a=group:BUNDLE "), (std::vector<std::string>{"128", "0", "2"}))
        << offer;
}

// Checks that `offer` names the data channel, its first m-line, as the tag of its BUNDLE group,
// which the ICE candidates name, see Tracker::sendIce().
void expectDataChannelIsTheBundleTag(const std::string& offer)
{
    const auto dataChannel = std::to_string(kDataChannelMid);
    const auto bundled = valuesOf(offer, "a=group:BUNDLE ");
    ASSERT_FALSE(bundled.empty()) << offer;
    EXPECT_EQ(bundled.front(), dataChannel) << offer;
    EXPECT_EQ(valuesOf(offer, "a=mid:").front(), dataChannel) << offer;

    // As the tag it holds the address:port of the group, instead of being `bundle-only` on 0.
    const auto tagSection = mediaSectionOf(offer, std::to_string(kDataChannelMid));
    EXPECT_FALSE(tagSection.starts_with("m=application 0 ")) << tagSection;
    EXPECT_EQ(tagSection.find("a=bundle-only"), std::string::npos) << tagSection;
}

// Given: a session no Device has been added to yet, as the JSON-RPC signaling opens one.
// When: its offer is built, and then the one after a Device is added.
// Expect: the first offer carries the data channel alone, and the second one appends the m-line
//     of the Device after it. An offer may gain m-lines but cannot reorder the ones the client
//     has seen, which is why the data channel is the first m-line of every offer.
TEST_F(WebRtcSession, DevicesFollowTheDataChannel)
{
    std::string offer = m_session->constructSdp();
    EXPECT_EQ(valuesOf(offer, "a=mid:"), (std::vector<std::string>{"128"})) << offer;
    expectDataChannelIsTheBundleTag(offer);

    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    offer = m_session->constructSdp();
    EXPECT_EQ(valuesOf(offer, "a=mid:"), (std::vector<std::string>{"128", "0"})) << offer;
    EXPECT_EQ(valuesOf(offer, "a=group:BUNDLE "), (std::vector<std::string>{"128", "0"})) << offer;
    expectDataChannelIsTheBundleTag(offer);
}

// Given: a Device with a video and an audio track, both taken into the BUNDLE group.
// When: the offer is built.
// Expect: the tag is the only bundled m-line that is not `bundle-only` (RFC 8843 section 7.5).
//     The candidates name the tag, so it has to be the m-line that holds the transport.
TEST_F(WebRtcSession, OnlyTheBundleTagIsNotBundleOnly)
{
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));

    const std::string offer = m_session->constructSdp();
    ASSERT_EQ(valuesOf(offer, "a=group:BUNDLE "), (std::vector<std::string>{"128", "0", "1"}))
        << offer;
    expectDataChannelIsTheBundleTag(offer);

    for (const auto& mid: {"0"s, "1"s})
        EXPECT_NE(mediaSectionOf(offer, mid).find("a=bundle-only"), std::string::npos) << offer;
}

// Given: the client names a Device the session does not stream.
// Expect: each command reports nodata for that Device instead of crashing the server.
TEST_F(WebRtcSession, CommandForUnknownDevice)
{
    const auto unknown = nx::Uuid::createUuid();
    const auto consumer = m_session->consumer();
    const std::vector<std::function<void(Consumer::StatusHandler)>> commands{
        [&](auto handler) { consumer->seek(unknown, /*timestampUs*/ 0, handler); },
        [&](auto handler)
        { consumer->changeQuality(unknown, nx::vms::api::StreamIndex::secondary, handler); },
        [&](auto handler) { consumer->pause(unknown, handler); },
        [&](auto handler) { consumer->resume(unknown, handler); },
        [&](auto handler) { consumer->nextFrame(unknown, handler); },
    };
    for (const auto& command: commands)
    {
        std::promise<std::pair<nx::Uuid, Consumer::StreamStatus>> reported;
        command(
            [&](nx::Uuid id, Consumer::StreamStatus status) { reported.set_value({id, status}); });
        auto result = reported.get_future();
        ASSERT_EQ(result.wait_for(10s), std::future_status::ready);
        EXPECT_EQ(result.get(), std::pair(unknown, Consumer::nodata));
    }
}

// Given: a Device streaming H.264.
// When: the offer is built.
// Expect: its m-line offers every video codec, each under a payload type and with feedback of
//     its own. The audio m-line offers the audio codecs the same way.
TEST_F(WebRtcSession, VideoMLineOffersEveryCodec)
{
    m_videoCodec = AV_CODEC_ID_H264;
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));

    const std::string offer = m_session->constructSdp();
    EXPECT_NE(offer.find(" UDP/TLS/RTP/SAVPF 96 100 103 101\r\n"), std::string::npos) << offer;
    EXPECT_NE(offer.find("a=fmtp:96 packetization-mode=1;level-asymmetry-allowed=1;"
                         "profile-level-id=42e01f\r\n"),
        std::string::npos)
        << offer;
    EXPECT_NE(offer.find("a=rtpmap:100 H265/90000\r\n"), std::string::npos) << offer;
    EXPECT_NE(offer.find("a=rtpmap:101 VP8/90000\r\n"), std::string::npos) << offer;
    EXPECT_NE(offer.find("a=rtpmap:103 AV1/90000\r\n"), std::string::npos) << offer;
    EXPECT_EQ(offer.find("VP9"), std::string::npos) << offer;
    EXPECT_NE(offer.find("a=rtcp-fb:96 nack\r\n"), std::string::npos) << offer;
    EXPECT_NE(offer.find("a=rtcp-fb:100 nack\r\n"), std::string::npos) << offer;
}

// Given: a Device streaming H.264 on an m-line the client took both codecs of, which then
//     switches to H.265.
// When: the switch is made.
// Expect: it goes through, and the client is told nothing: the m-line, its mid and its ssrc are
//     the ones it already knows, and only the payload type of the packets changes.
TEST_F(WebRtcSession, VideoCodecSwitchKeepsTheTrack)
{
    m_videoCodec = AV_CODEC_ID_H264;
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_EQ(mids, (std::vector<std::string>{"128", "0"}));
    ASSERT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, mids, {{"0", "96 100"}})));
    ASSERT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));

    const Track* track = m_session->tracks()->videoTrack(streamOf(m_a));
    ASSERT_TRUE(track);
    const auto ssrc = track->ssrc;
    const auto mid = track->mid;

    ASSERT_TRUE(m_lastDevice);
    m_lastDevice->setVideoCodec(AV_CODEC_ID_H265);
    ASSERT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));

    EXPECT_EQ(track->ssrc, ssrc);
    EXPECT_EQ(track->mid, mid);
    EXPECT_EQ(track->payloadType, 100);
}

// Given: a Device streaming VP8 on an m-line the client took only H.264 of -- what a browser
//     without VP8 and H.265 answers.
// When: its first packet arrives, then it switches to H.264, then to H.265.
// Expect: a codec the client left out is refused, building no encoder or keeping the one that
//     streams; the codec the client took goes through.
TEST_F(WebRtcSession, CodecTheClientLeftOutIsRefused)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, mids, {{"0", "96"}})));

    EXPECT_FALSE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));
    EXPECT_EQ(encoderOf(streamOf(m_a), TrackType::video), nullptr);

    ASSERT_TRUE(m_lastDevice);
    m_lastDevice->setVideoCodec(AV_CODEC_ID_H264);
    ASSERT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));
    const auto* encoder = encoderOf(streamOf(m_a), TrackType::video);

    m_lastDevice->setVideoCodec(AV_CODEC_ID_H265);
    EXPECT_FALSE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));
    EXPECT_EQ(encoderOf(streamOf(m_a), TrackType::video), encoder);
}

// Given: a Device whose audio track streams G.711 mu-law on an m-line the client took every
//     codec of.
// When: its audio changes to A-law.
// Expect: the switch goes through on the same ssrc, under the payload type of A-law.
TEST_F(WebRtcSession, AudioCodecSwitchKeepsTheTrack)
{
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));
    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_EQ(mids, (std::vector<std::string>{"128", "0", "1"}));
    ASSERT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, mids, {{"1", "0 8 9"}})));
    ASSERT_TRUE(deliverPacket(streamOf(m_d), QnAbstractMediaData::AUDIO));

    const Track* track = m_session->tracks()->audioTrack(streamOf(m_d));
    ASSERT_TRUE(track);
    const auto ssrc = track->ssrc;

    ASSERT_TRUE(m_lastDevice);
    m_lastDevice->setAudioCodec(AV_CODEC_ID_PCM_ALAW);
    ASSERT_TRUE(deliverPacket(streamOf(m_d), QnAbstractMediaData::AUDIO));

    EXPECT_EQ(track->ssrc, ssrc);
    EXPECT_EQ(track->payloadType, 8);
}

// Given: a Device that started streaming VP8 before the answer, which takes the video track
//     but not VP8.
// When: the answer is applied, and the Device streams VP8 again, as after a seek.
// Expect: the session goes on, and the Device is stopped, and stopped again by its next packet:
//     the receiver would drop every one of them.
TEST_F(WebRtcSession, StreamedCodecLeftOutOfTheAnswer)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_lastDevice);
    const Device* device = m_lastDevice;

    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));
    ASSERT_TRUE(m_session->processSdpAnswer(makeAnswer(mids, mids, {{"0", "96 100"}})));

    // Consumer::stopStream() runs in the session thread.
    for (int i = 0; i < 1000 && !device->suspended(); ++i)
        std::this_thread::sleep_for(10ms);
    EXPECT_TRUE(device->suspended());

    const auto encoder = m_session->consumer()->encoderFor(
        streamOf(m_a), packetOf(streamOf(m_a), QnAbstractMediaData::VIDEO));
    ASSERT_FALSE(encoder);
    EXPECT_EQ(encoder.error(), Consumer::StreamStatus::codecNotSupported);
}

// Given: a streaming Device.
// When: it is stopped from the session thread, as a provider does from inside its own locks.
// Expect: the stop is posted, not run inline: suspend() would take those locks again.
TEST_F(WebRtcSession, DeviceIsStoppedLater)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_lastDevice);
    const Device* device = m_lastDevice;

    std::promise<bool> suspendedInline;
    m_session->consumer()->runInMuxingThread(
        [&]()
        {
            m_session->consumer()->stopStream(
                streamOf(m_a), Consumer::StreamStatus::codecNotSupported);
            suspendedInline.set_value(device->suspended());
        });
    EXPECT_FALSE(suspendedInline.get_future().get());

    for (int i = 0; i < 1000 && !device->suspended(); ++i)
        std::this_thread::sleep_for(10ms);
    EXPECT_TRUE(device->suspended());
}

// Given: a Device added mid-session, which streams before the client has answered the offer
//     that carries its m-line.
// When: it changes codec.
// Expect: it goes through: the answer checks whatever is streamed by then.
TEST_F(WebRtcSession, CodecSwitchBeforeTheAnswer)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    (void) m_session->constructSdp();
    ASSERT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));

    ASSERT_TRUE(m_lastDevice);
    m_lastDevice->setVideoCodec(AV_CODEC_ID_H264);
    EXPECT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));
    EXPECT_EQ(m_session->tracks()->videoTrack(streamOf(m_a))->payloadType, 96);
}

// Given: a Device just added to the session, which has sent nothing yet.
// When: the offer is built.
// Expect: its tracks are offered with every codec, with no encoder built yet.
TEST_F(WebRtcSession, OfferNeedsNoEncoder)
{
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));
    EXPECT_EQ(encoderOf(streamOf(m_d), TrackType::video), nullptr);
    EXPECT_EQ(encoderOf(streamOf(m_d), TrackType::audio), nullptr);

    const std::string offer = m_session->constructSdp();
    EXPECT_NE(offer.find(" UDP/TLS/RTP/SAVPF 96 100 103 101\r\n"), std::string::npos) << offer;
    EXPECT_NE(offer.find(" UDP/TLS/RTP/SAVPF 0 8 9 111\r\n"), std::string::npos) << offer;
    EXPECT_EQ(offer.find("\r\nm=video 0 "), std::string::npos) << offer;
    EXPECT_EQ(offer.find("\r\nm=audio 0 "), std::string::npos) << offer;
}

// Given: a Device streaming VP8 on an m-line the client took every codec of.
// When: the first packet of its video track arrives.
// Expect: a VP8 encoder is built under the offered payload type and ssrc; the audio track is
//     left alone.
TEST_F(WebRtcSession, FirstPacketBuildsTheEncoder)
{
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));
    const auto mids = valuesOf(m_session->constructSdp(), "a=mid:");
    ASSERT_TRUE(m_session->processSdpAnswer(
        makeAnswer(mids, mids, {{"0", "96 100 103 101"}, {"1", "0 8 9 111"}})));

    const Track* track = m_session->tracks()->videoTrack(streamOf(m_d));
    ASSERT_TRUE(track);
    const auto ssrc = track->ssrc;

    ASSERT_TRUE(deliverPacket(streamOf(m_d), QnAbstractMediaData::VIDEO));
    const auto* encoder = encoderOf(streamOf(m_d), TrackType::video);
    ASSERT_TRUE(encoder);
    EXPECT_FALSE(encoderOf(streamOf(m_d), TrackType::audio));

    // The next packet in the same codec goes on with the same encoder.
    const auto next = m_session->consumer()->encoderFor(
        streamOf(m_d), packetOf(streamOf(m_d), QnAbstractMediaData::VIDEO));
    ASSERT_TRUE(next);
    EXPECT_EQ(*next, encoder);

    EXPECT_EQ(encoder->sourceCodec(), AV_CODEC_ID_VP8);
    EXPECT_EQ(encoder->payloadType(), 101);
    EXPECT_EQ(track->payloadType, 101);
    EXPECT_EQ(track->ssrc, ssrc);
}

// Given: a session that asked for nothing.
// When: a Device is added.
// Expect: it is told to send its video as it is, and its audio as it is or in PCMU.
TEST_F(WebRtcSession, RequirementsOfASessionThatAskedForNothing)
{
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_requirements);

    EXPECT_FALSE(m_requirements->transcodeVideo);

    EXPECT_EQ(m_requirements->audioCodecs,
        (std::set<AVCodecID>{AV_CODEC_ID_PCM_MULAW,
            AV_CODEC_ID_PCM_ALAW,
            AV_CODEC_ID_ADPCM_G722,
            AV_CODEC_ID_OPUS}));
    EXPECT_EQ(m_requirements->audioCodec, AV_CODEC_ID_PCM_MULAW);
}

// Given: a session that asked for a resolution.
// When: a Device is added.
// Expect: it is told to transcode its video, into VP8 within that resolution.
TEST_F(WebRtcSession, RequirementsOfASessionThatAskedForAResolution)
{
    m_session->setTranscodingParams(
        /*transcodingParams*/ {},
        nx::vms::api::ResolutionData(QSize(320, 240)),
        /*resolutionWhenTranscoding*/ std::nullopt);
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_requirements);

    EXPECT_TRUE(m_requirements->transcodeVideo);
    ASSERT_TRUE(m_requirements->videoConfig);
    EXPECT_EQ(m_requirements->videoConfig->targetCodecId, AV_CODEC_ID_VP8);
    EXPECT_EQ(m_requirements->videoConfig->outputResolutionLimit, QSize(320, 240));
}

// Given: a session that asked for a video codec.
// When: a Device is added.
// Expect: it is told to transcode into that codec. One that cannot be sent leaves nothing to
//     transcode into, and the Device is refused rather than stream something else.
TEST_F(WebRtcSession, RequirementsOfASessionThatAskedForACodec)
{
    m_session->setTranscodingParams(/*transcodingParams*/ {},
        /*resolution*/ std::nullopt,
        /*resolutionWhenTranscoding*/ std::nullopt,
        QString("h264"));
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_requirements);
    EXPECT_TRUE(m_requirements->transcodeVideo);
    ASSERT_TRUE(m_requirements->videoConfig);
    EXPECT_EQ(m_requirements->videoConfig->targetCodecId, AV_CODEC_ID_H264);

    m_session->setTranscodingParams(/*transcodingParams*/ {},
        /*resolution*/ std::nullopt,
        /*resolutionWhenTranscoding*/ std::nullopt,
        QString("vp9"));
    EXPECT_FALSE(m_session->createProvider(m_c->getId(), std::nullopt, {}, std::nullopt));
    EXPECT_FALSE(m_requirements->videoConfig);
}

// Given: a Device streaming MJPEG, which no m-line offers, in a session that asked for nothing.
// When: it is added and its first packet arrives.
// Expect: it is added, video not being transcoded unless asked for, and stopped at that packet.
TEST_F(WebRtcSession, CodecNothingCanSendStopsTheDevice)
{
    m_videoCodec = AV_CODEC_ID_MJPEG;
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));

    const auto encoder = m_session->consumer()->encoderFor(
        streamOf(m_a), packetOf(streamOf(m_a), QnAbstractMediaData::VIDEO));
    ASSERT_FALSE(encoder);
    EXPECT_EQ(encoder.error(), Consumer::StreamStatus::codecNotSupported);
}

// Given: a Device with Opus audio.
// When: its audio starts.
// Expect: it goes as it is, under the payload type Opus is offered under.
TEST_F(WebRtcSession, OpusAudioGoesAsItIs)
{
    m_audioCodec = AV_CODEC_ID_OPUS;
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));

    ASSERT_TRUE(deliverPacket(streamOf(m_d), QnAbstractMediaData::AUDIO));
    const Track* track = m_session->tracks()->audioTrack(streamOf(m_d));
    ASSERT_TRUE(track);
    EXPECT_EQ(track->payloadType, 111);
}

// Given: a Device streaming AV1.
// When: its video starts.
// Expect: it goes as it is, under the payload type AV1 is offered under.
TEST_F(WebRtcSession, Av1VideoGoesAsItIs)
{
    m_videoCodec = AV_CODEC_ID_AV1;
    ASSERT_TRUE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));

    ASSERT_TRUE(deliverPacket(streamOf(m_a), QnAbstractMediaData::VIDEO));
    const Track* track = m_session->tracks()->videoTrack(streamOf(m_a));
    ASSERT_TRUE(track);
    EXPECT_EQ(track->payloadType, 103);
}

// The same session on a Server whose settings forbid transcoding.
class WebRtcSessionWithoutVideoTranscoding: public WebRtcSession
{
protected:
    WebRtcSessionWithoutVideoTranscoding() { m_transcodePolicy.disableTranscoding = true; }
};

// Given: a session that asked for a resolution, on a Server that may not transcode.
// When: a Device is added.
// Expect: it is refused before it gets any m-line: the video asked for cannot be made.
TEST_F(WebRtcSessionWithoutVideoTranscoding, VideoAskedForIsRefused)
{
    m_session->setTranscodingParams(
        /*transcodingParams*/ {},
        nx::vms::api::ResolutionData(QSize(320, 240)),
        /*resolutionWhenTranscoding*/ std::nullopt);
    EXPECT_FALSE(m_session->createProvider(m_a->getId(), std::nullopt, {}, std::nullopt));
    EXPECT_EQ(valuesOf(m_session->constructSdp(), "a=mid:"), (std::vector<std::string>{"128"}));
}

// Given: a session that asked for nothing, on a Server that may not transcode.
// When: a Device is added.
// Expect: its audio is still transcoded when needed: the setting covers video only.
TEST_F(WebRtcSessionWithoutVideoTranscoding, AudioIsTranscodedAnyway)
{
    ASSERT_TRUE(m_session->createProvider(m_d->getId(), std::nullopt, {}, std::nullopt));
    ASSERT_TRUE(m_requirements);
    EXPECT_FALSE(m_requirements->videoConfig);
    EXPECT_EQ(m_requirements->audioCodec, AV_CODEC_ID_PCM_MULAW);
}

} // namespace
} // namespace nx::webrtc::test
