// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <thread>

#include <gtest/gtest.h>

#if defined(_WIN32)
    #include <windows.h>
#endif

extern "C" {
#include <libavutil/hwcontext.h>
} // extern "C"

#include <core/resource/camera_media_stream_info.h>
#include <core/resource/resource.h>
#include <core/resource/resource_property_key.h>
#include <decoders/video/ffmpeg_video_decoder.h>
#include <nx/fusion/model_functions.h>
#include <nx/media/ffmpeg/demuxer.h>
#include <nx/streaming/abstract_stream_data_provider.h>
#include <transcoding/ffmpeg_video_transcoder.h>
#include <transcoding/transcoding_utils.h>
#include <transcoding/video_processor.h>

QnWritableCompressedVideoDataPtr getVideoData()
{
    QnWritableCompressedVideoDataPtr videoData(new QnWritableCompressedVideoData(1024));
    videoData->compressionType = AV_CODEC_ID_H264;
    return videoData;
}

TEST(FfmpegVideoTranscoder, ResolutionTest)
{
    {
        // Round target resolution if there is no filters
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H264;
        config.sourceResolution = QSize(720, 570);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(720, 572));
    }

    {
        // Use max resolution from resource.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H263P;
        config.sourceResolution = QSize(1920, 1080);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(1920, 1080));
    }
    {
        // Stream 4k as is.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H264;
        config.sourceResolution = QSize(4096, 2160);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(4096, 2160));
    }
    {
        // Stream 4k downscaled due to codec restrictions.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H263P;
        config.sourceResolution = QSize(4096, 2160);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(2048, 1080));
    }
    {
        // Use target resolution.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H263P;
        config.sourceResolution = QSize(1920, 1080);
        config.outputResolutionLimit = QSize(0, 720);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(1280, 720));
    }
    {
        // Use target resolution and codec restriction.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H263P;
        config.sourceResolution = QSize(3820, 2160);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        config.outputResolutionLimit = QSize(0, 1200);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(2048, 1152));
    }
    {
        // Rotation
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H264;
        config.sourceResolution = QSize(4096, 2160);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        nx::core::transcoding::Settings settings;
        settings.rotation = 90;
        auto filters = std::make_unique<nx::core::transcoding::FilterChain>(settings);
        transcoder.setFilterChain(std::move(filters));
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(2160, 4096));
    }
    {
        // Use rotation and codec restriction after rotation.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H263P;
        config.sourceResolution = QSize(3820, 2160);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        nx::core::transcoding::Settings settings;
        settings.rotation = 90;
        auto filters = std::make_unique<nx::core::transcoding::FilterChain>(settings);
        transcoder.setFilterChain(std::move(filters));
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(652, 1152));
    }
    {
        // Resolution rounding down.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H263P;
        config.sourceResolution = QSize(1280, 960);
        config.outputResolutionLimit = QSize(641, 480);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(640, 480));
    }
    {
        // Resolution rounding up and down.
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H263P;
        config.sourceResolution = QSize(1280, 960);
        config.outputResolutionLimit = QSize(639, 481);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(640, 480));
    }
    {
        // Target should not upscale
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H264;
        config.sourceResolution = QSize(640, 480);
        config.outputResolutionLimit = QSize(1280, 960);
        QnFfmpegVideoTranscoder transcoder(config, nullptr);
        ASSERT_TRUE(transcoder.open(getVideoData()));
        ASSERT_EQ(transcoder.getOutputResolution(), QSize(640, 480));
    }
}

TEST(FfmpegVideoTranscoder, MinResolution)
{
    const auto zoomed = [](double size)
    {
        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H264;
        config.sourceResolution = QSize(1920, 1080);
        auto result = std::make_unique<QnFfmpegVideoTranscoder>(config, nullptr);
        nx::core::transcoding::Settings settings;
        settings.zoomWindow = QRectF(0.5, 0.5, size, size);
        result->setFilterChain(std::make_unique<nx::core::transcoding::FilterChain>(settings));
        return result;
    };

    EXPECT_TRUE(zoomed(0.1)->prepare());

    const auto tooSmall = zoomed(0.05);
    EXPECT_FALSE(tooSmall->prepare());
    EXPECT_TRUE(tooSmall->isOutputTooSmall());
    EXPECT_FALSE(tooSmall->open(getVideoData()));
}

std::unique_ptr<QnFfmpegVideoTranscoder> createTranscoder(
    const QnConstCompressedVideoDataPtr& videoData)
{
    QnFfmpegVideoTranscoder::Config config;
    config.targetCodecId = AV_CODEC_ID_H264;
    config.useMultiThreadEncode = true;
    config.decoderConfig.mtDecodePolicy = MultiThreadDecodePolicy::enabled;
    config.quality = Qn::StreamQuality::highest;
    auto transcoder = std::make_unique<QnFfmpegVideoTranscoder>(config, nullptr);

    if (!transcoder->open(videoData))
        return nullptr;

    return transcoder;
}

TEST(FfmpegVideoTranscoder, FlushBFrames)
{
    QFile mkvFile(":/test_b_frames.mkv");
    ASSERT_TRUE(mkvFile.open(QIODevice::ReadOnly));
    QByteArray mkvByteArray = mkvFile.readAll();

    auto ioInput = nx::media::ffmpeg::fromBuffer(
        (const uint8_t*)mkvByteArray.data(), mkvByteArray.size());

    ASSERT_TRUE(ioInput);
    nx::media::ffmpeg::Demuxer demuxer;
    ASSERT_TRUE(demuxer.open(std::move(ioInput)));

    int inputFrames = 0;
    int outFrames = 0;
    std::unique_ptr<QnFfmpegVideoTranscoder> transcoder;
    while(true)
    {
        auto videoData = demuxer.getNextData();
        if (!videoData)
            break;

        if (!transcoder)
            transcoder = createTranscoder(std::dynamic_pointer_cast<QnCompressedVideoData>(videoData));
        ASSERT_TRUE(transcoder != nullptr);

        QnAbstractMediaDataPtr result;
        ++inputFrames;
        transcoder->transcodePacket(videoData, &result);
        if (result && result->dataSize() > 0)
            ++outFrames;
    }
    // Flush
    while (true)
    {
        QnAbstractMediaDataPtr result;
        transcoder->transcodePacket(QnAbstractMediaDataPtr(), &result);
        if (!result || result->dataSize() == 0)
            break;

        NX_DEBUG(this, "flushed packet: %1", result);
        ++outFrames;
    }
    ASSERT_EQ(outFrames, inputFrames);
}

namespace {

struct HwAcceleration
{
    explicit HwAcceleration(bool value) { nx::transcoding::setHwAccelerationEnabled(value); }
    ~HwAcceleration() { nx::transcoding::setHwAccelerationEnabled(false); }
};

// The device the transcoder opens; NX_HW_ACCELERATION_DEVICE sets the device setting.
std::shared_ptr<AVBufferRef> hwDevice()
{
    if (const char* setting = std::getenv("NX_HW_ACCELERATION_DEVICE"))
        nx::transcoding::setHwAccelerationDevice(setting);
    AVBufferRef* device = nx::transcoding::createHwDevice();
    if (!device)
        return nullptr;
    return std::shared_ptr<AVBufferRef>(device, [](AVBufferRef* d) { av_buffer_unref(&d); });
}

bool hasHwDevice()
{
    static const bool result = (bool) hwDevice();
    return result;
}

AVPixelFormat hwPixelFormat()
{
    static const AVPixelFormat result = nx::transcoding::hwBackend(hwDevice().get()).pixelFormat;
    return result;
}

// The test video is 128x128; NVIDIA encodes nothing under about 145 pixels across.
const QSize kEncoderSize(160, 160);

nx::core::transcoding::Settings resizedTo(const QSize& size)
{
    nx::core::transcoding::Settings settings;
    settings.resolution = size;
    return settings;
}

struct TranscodeResult
{
    int inputFrames = 0;
    int outputFrames = 0;
    int decodedFrames = 0; //< Output frames decoded back in software.
    QSize outputSize;
    AVPixelFormat encoderFormat = AV_PIX_FMT_NONE;
    int extradataSize = 0;
};

// With twoChannels, channel 0 gets only the first frame and channel 1 the whole stream, so on
// flush channel 0's decoder runs dry while channel 1's still holds frames.
TranscodeResult transcode(const QByteArray& media,
    QnFfmpegVideoTranscoder::Config config,
    const nx::core::transcoding::Settings& settings = {},
    bool twoChannels = false)
{
    TranscodeResult result;
    nx::media::ffmpeg::Demuxer demuxer;
    if (!demuxer.open(nx::media::ffmpeg::fromBuffer((const uint8_t*) media.data(), media.size())))
        return result;

    std::unique_ptr<QnFfmpegVideoTranscoder> transcoder;
    std::unique_ptr<QnFfmpegVideoDecoder> decoder;
    const auto decode = [&](const QnConstCompressedVideoDataPtr& video)
    {
        CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());
        const bool decoded = decoder->decode(video, &frame);
        result.decodedFrames += decoded;
        return decoded;
    };
    const auto count = [&](const QnAbstractMediaDataPtr& packet)
    {
        if (!packet || packet->dataSize() == 0)
            return false;
        const auto video = std::dynamic_pointer_cast<QnCompressedVideoData>(packet);
        result.outputSize = QSize(video->width, video->height);
        ++result.outputFrames;
        if (!decoder)
            decoder = std::make_unique<QnFfmpegVideoDecoder>(DecoderConfig(), nullptr, video);
        decode(video);
        return true;
    };
    const auto feed = [&](const QnConstCompressedVideoDataPtr& video)
    {
        ++result.inputFrames;
        QnAbstractMediaDataPtr packet;
        transcoder->transcodePacket(video, &packet);
        count(packet);
    };

    while (auto data = demuxer.getNextData())
    {
        auto video = std::dynamic_pointer_cast<QnCompressedVideoData>(data);
        if (!video)
            continue;
        if (!transcoder)
        {
            transcoder = std::make_unique<QnFfmpegVideoTranscoder>(config, nullptr);
            transcoder->setFilterChain(
                std::make_unique<nx::core::transcoding::FilterChain>(settings));
            if (!transcoder->open(video))
                return result;
            result.encoderFormat = transcoder->getCodecContext()->pix_fmt;
            result.extradataSize = transcoder->getCodecContext()->extradata_size;
        }
        if (twoChannels)
        {
            if (result.inputFrames == 0)
                feed(video);
            video.reset(video->clone());
            video->channelNumber = 1;
        }
        feed(video);
    }
    for (bool flushed = true; transcoder && flushed;)
    {
        QnAbstractMediaDataPtr packet;
        transcoder->transcodePacket(QnAbstractMediaDataPtr(), &packet);
        flushed = count(packet);
    }
    while (decoder && decode(nullptr))
    {
    }
    return result;
}

QByteArray readFile(const QString& name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

qint64 lastFrameTime(const QByteArray& media)
{
    qint64 result = 0;
    nx::media::ffmpeg::Demuxer demuxer;
    if (demuxer.open(nx::media::ffmpeg::fromBuffer((const uint8_t*) media.data(), media.size())))
    {
        while (auto data = demuxer.getNextData())
            result = std::max(result, data->timestamp);
    }
    return result;
}

// Luma blocks of distinct brightness, 4 across and 3 down, so that a wrong crop offset or
// rotation direction moves them.
CLVideoDecoderOutputPtr blocks(const QSize& size)
{
    CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());
    frame->reallocate(size, AV_PIX_FMT_YUV420P);
    for (int y = 0; y < size.height(); ++y)
    {
        for (int x = 0; x < size.width(); ++x)
        {
            frame->data[0][y * frame->linesize[0] + x] =
                16 + x * 4 / size.width() * 50 + y * 3 / size.height() * 15;
        }
    }
    memset(frame->data[1], 128, frame->linesize[1] * size.height() / 2);
    memset(frame->data[2], 128, frame->linesize[2] * size.height() / 2);
    return frame;
}

double meanLumaDifference(const CLVideoDecoderOutputPtr& a, const CLVideoDecoderOutputPtr& b)
{
    int64_t sum = 0;
    for (int y = 0; y < a->height; ++y)
    {
        for (int x = 0; x < a->width; ++x)
        {
            sum +=
                std::abs(a->data[0][y * a->linesize[0] + x] - b->data[0][y * b->linesize[0] + x]);
        }
    }
    return double(sum) / (a->width * a->height);
}

std::chrono::milliseconds cpuTime()
{
#if defined(_WIN32)
    FILETIME creation, exit, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user);
    return std::chrono::milliseconds( //< In 100 ns units.
        (std::bit_cast<uint64_t>(kernel) + std::bit_cast<uint64_t>(user)) / 10'000);
#else
    return std::chrono::milliseconds(std::clock() * 1000 / CLOCKS_PER_SEC);
#endif
}

// A frames context on the device, as each channel's hardware decoder has one of its own.
std::shared_ptr<AVBufferRef> deviceFrames(AVBufferRef* device, const QSize& size)
{
    std::shared_ptr<AVBufferRef> result(
        av_hwframe_ctx_alloc(device), [](AVBufferRef* frames) { av_buffer_unref(&frames); });
    if (!result)
        return nullptr;
    auto context = (AVHWFramesContext*) result->data;
    context->format = nx::transcoding::hwBackend(device).pixelFormat;
    context->sw_format = AV_PIX_FMT_NV12;
    context->width = size.width();
    context->height = size.height();
    return av_hwframe_ctx_init(result.get()) < 0 ? nullptr : result;
}

CLVideoDecoderOutputPtr upload(AVBufferRef* frames, const CLVideoDecoderOutputPtr& frame)
{
    const auto source = frame->scaled(frame->size(), AV_PIX_FMT_NV12);
    CLVideoDecoderOutputPtr result(new CLVideoDecoderOutput());
    if (!source || av_hwframe_get_buffer(frames, result.data(), 0) < 0
        || av_hwframe_transfer_data(result.data(), source.data(), 0) < 0)
    {
        return {};
    }
    return result;
}

} // namespace

TEST(FfmpegVideoTranscoder, Hardware)
{
    if (!hasHwDevice())
        GTEST_SKIP() << "No hardware device";

    const HwAcceleration hwAcceleration(true);

    // 4:4:4 decodes in software, 4:2:0 on the device.
    struct Case
    {
        QString file;
        QSize size; //< Empty for the source size.
        QSize expectedSize;
    };
    const std::vector<Case> cases{{":/test_b_frames.mkv", kEncoderSize, kEncoderSize},
        {":/test_420_b_frames.mkv", kEncoderSize, kEncoderSize},
        {":/test_420_b_frames.mkv", QSize(), QSize(256, 144)}};
    for (const auto& [file, size, expectedSize]: cases)
    {
        for (const AVCodecID codec: {AV_CODEC_ID_H264, AV_CODEC_ID_HEVC})
        {
            SCOPED_TRACE(
                nx::format("%1 %2 %3", file, size, avcodec_get_name(codec)).toStdString());
            QnFfmpegVideoTranscoder::Config config;
            config.targetCodecId = codec;
            const auto result = transcode(readFile(file),
                config,
                size.isEmpty() ? nx::core::transcoding::Settings() : resizedTo(size));

            ASSERT_EQ(result.encoderFormat, hwPixelFormat());
            EXPECT_GT(result.extradataSize, 0); //< The muxer takes the parameter sets from there.
            ASSERT_GT(result.inputFrames, 0);
            ASSERT_EQ(result.outputFrames, result.inputFrames);
            ASSERT_EQ(result.decodedFrames, result.outputFrames);
            ASSERT_EQ(result.outputSize, expectedSize);
        }
    }
}

TEST(VideoProcessor, DeviceMatchesSoftware)
{
    const auto device = hwDevice();
    if (!device)
        GTEST_SKIP() << "No hardware device";

    const QSize sourceSize(640, 360);
    nx::core::transcoding::Settings scale;
    scale.resolution = QSize(320, 180);
    nx::core::transcoding::Settings stretch;
    stretch.resolution = QSize(96, 160);
    std::vector<nx::core::transcoding::Settings> cases{scale, stretch};

    nx::core::transcoding::Settings crop;
    crop.zoomWindow = QRectF(0.3, 0.2, 0.5, 0.6);
    cases.push_back(crop);
    crop.resolution = QSize(160, 96);
    cases.push_back(crop);
    for (const int rotation: {90, 180, 270})
    {
        nx::core::transcoding::Settings rotate;
        rotate.rotation = rotation;
        cases.push_back(rotate);
    }
    crop.rotation = 270;
    crop.resolution = QSize(96, 160);
    cases.push_back(crop);

    // Rounds to an empty rect, which software leaves uncropped.
    nx::core::transcoding::Settings tinyCrop;
    tinyCrop.zoomWindow = QRectF(0.5, 0.5, 0.001, 0.001);
    cases.push_back(tinyCrop);

    for (const auto& settings: cases)
    {
        SCOPED_TRACE(nx::format("rotation %1, crop %2, resolution %3",
            settings.rotation,
            settings.zoomWindow,
            settings.resolution.value_or(QSize()))
                .toStdString());
        nx::core::transcoding::FilterChain filters(settings);
        filters.prepare(sourceSize);
        const QSize targetSize = filters.apply(sourceSize);

        nx::transcoding::VideoProcessor software(filters, sourceSize, targetSize, nullptr);
        nx::transcoding::VideoProcessor hardware(filters, sourceSize, targetSize, device.get());
        ASSERT_TRUE(hardware.isHardware());

        const auto expected = software.process(blocks(sourceSize));
        const auto onDevice = hardware.process(blocks(sourceSize));
        ASSERT_TRUE(expected && onDevice);
        ASSERT_TRUE(onDevice->hw_frames_ctx);
        const auto actual = onDevice->toSystemMemory();
        ASSERT_TRUE(actual);
        ASSERT_EQ(actual->size(), targetSize);
        ASSERT_EQ(expected->size(), targetSize);
        EXPECT_LT(meanLumaDifference(expected, actual), 3);
    }
}

TEST(VideoProcessor, SoftwareOnlyFiltersStayInSoftware)
{
    const auto device = hwDevice();
    if (!device)
        GTEST_SKIP() << "No hardware device";

    nx::core::transcoding::Settings settings;
    settings.enhancement.enabled = true;
    nx::core::transcoding::FilterChain filters(settings);
    const QSize sourceSize(640, 360);
    filters.prepare(sourceSize);
    nx::transcoding::VideoProcessor processor(
        filters, sourceSize, filters.apply(sourceSize), device.get());
    ASSERT_FALSE(processor.isHardware());
}

// Alternating channels with frames contexts of their own keep their graphs: a rebuilt graph would
// give its output a new frames context.
TEST(VideoProcessor, ChannelsKeepTheirGraphs)
{
    const auto device = hwDevice();
    if (!device)
        GTEST_SKIP() << "No hardware device";

    nx::core::transcoding::Settings settings;
    settings.resolution = QSize(320, 180);
    nx::core::transcoding::FilterChain filters(settings);
    const QSize sourceSize(640, 360);
    filters.prepare(sourceSize);
    nx::transcoding::VideoProcessor processor(
        filters, sourceSize, filters.apply(sourceSize), device.get());
    ASSERT_TRUE(processor.isHardware());

    const std::vector channels{
        deviceFrames(device.get(), sourceSize), deviceFrames(device.get(), sourceSize)};
    ASSERT_TRUE(channels[0] && channels[1]);

    // Kept alive, so that a freed frames context can't come back at the same address.
    std::vector<CLVideoDecoderOutputPtr> outputs;
    for (int i = 0; i < 2; ++i)
    {
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto input = upload(channels[channel].get(), blocks(sourceSize));
            ASSERT_TRUE(input);
            input->channel = channel;
            const auto output = processor.process(input);
            ASSERT_TRUE(output && output->hw_frames_ctx);
            outputs.push_back(output);
        }
    }
    EXPECT_EQ(outputs[0]->hw_frames_ctx->data, outputs[2]->hw_frames_ctx->data);
    EXPECT_EQ(outputs[1]->hw_frames_ctx->data, outputs[3]->hw_frames_ctx->data);
}

// Software filters feed the hardware encoder through an upload.
TEST(FfmpegVideoTranscoder, HardwareEncodesAfterSoftwareFilters)
{
    if (!hasHwDevice())
        GTEST_SKIP() << "No hardware device";

    const HwAcceleration hwAcceleration(true);

    QnFfmpegVideoTranscoder::Config config;
    config.targetCodecId = AV_CODEC_ID_H264;
    auto settings = resizedTo(kEncoderSize);
    settings.enhancement.enabled = true;
    const auto result = transcode(readFile(":/test_b_frames.mkv"), config, settings);

    ASSERT_EQ(result.encoderFormat, hwPixelFormat());
    ASSERT_GT(result.inputFrames, 0);
    ASSERT_EQ(result.outputFrames, result.inputFrames);
    ASSERT_EQ(result.decodedFrames, result.outputFrames);
    ASSERT_EQ(result.outputSize, kEncoderSize);
}

// Hardware filters feed a software encoder through a download.
TEST(FfmpegVideoTranscoder, HardwareFiltersBeforeSoftwareEncoder)
{
    if (!hasHwDevice())
        GTEST_SKIP() << "No hardware device";

    const HwAcceleration hwAcceleration(true);

    QnFfmpegVideoTranscoder::Config config;
    config.targetCodecId = AV_CODEC_ID_MJPEG;
    config.outputResolutionLimit = QSize(0, 64);
    const auto result = transcode(readFile(":/test_b_frames.mkv"), config);

    ASSERT_EQ(result.encoderFormat, AV_PIX_FMT_YUV420P);
    ASSERT_GT(result.inputFrames, 0);
    ASSERT_EQ(result.outputFrames, result.inputFrames);
    ASSERT_EQ(result.outputSize, QSize(64, 64));
}

TEST(FfmpegVideoTranscoder, SoftwareMjpeg)
{
    QnFfmpegVideoTranscoder::Config config;
    config.targetCodecId = AV_CODEC_ID_MJPEG;
    config.outputResolutionLimit = QSize(0, 64);
    const auto result = transcode(readFile(":/test_b_frames.mkv"), config);

    ASSERT_GT(result.inputFrames, 0);
    ASSERT_EQ(result.outputFrames, result.inputFrames);
    ASSERT_EQ(result.decodedFrames, result.outputFrames);
    ASSERT_EQ(result.outputSize, QSize(64, 64));
}

TEST(FfmpegVideoTranscoder, FlushTwoChannels)
{
    for (const bool hardware: {false, hasHwDevice()})
    {
        SCOPED_TRACE(hardware ? "hardware" : "software");
        const HwAcceleration hwAcceleration(hardware);

        QnFfmpegVideoTranscoder::Config config;
        config.targetCodecId = AV_CODEC_ID_H264;
        const auto result =
            transcode(readFile(":/test_b_frames.mkv"), config, resizedTo(kEncoderSize), true);

        ASSERT_GT(result.inputFrames, 2);
        EXPECT_EQ(result.outputFrames, result.inputFrames);
    }
}

// Only the last frame is past the start time. On flush the decoder holds it behind one that is
// dropped, which must not end the flush. Device decoding only: the software decoder stamps the
// frames of this B-frame stream out of order.
TEST(FfmpegVideoTranscoder, FlushPastDroppedFrame)
{
    if (!hasHwDevice())
        GTEST_SKIP() << "No hardware device";

    const HwAcceleration hwAcceleration(true);

    const QByteArray media = readFile(":/test_b_frames.mkv");
    QnFfmpegVideoTranscoder::Config config;
    config.targetCodecId = AV_CODEC_ID_H264;
    config.startTimeUs = lastFrameTime(media);
    ASSERT_EQ(transcode(media, config, resizedTo(kEncoderSize)).outputFrames, 1);
}

// Transcoders on threads of their own share the device.
TEST(FfmpegVideoTranscoder, HardwareInParallel)
{
    if (!hasHwDevice())
        GTEST_SKIP() << "No hardware device";

    const HwAcceleration hwAcceleration(true);
    const QByteArray media = readFile(":/test_420_b_frames.mkv");
    std::vector<TranscodeResult> results(4);
    std::vector<std::thread> threads;
    for (auto& result: results)
    {
        threads.emplace_back(
            [&media, &result]()
            {
                QnFfmpegVideoTranscoder::Config config;
                config.targetCodecId = AV_CODEC_ID_H264;
                result = transcode(media, config);
            });
    }
    for (auto& thread: threads)
        thread.join();

    for (const auto& result: results)
    {
        ASSERT_EQ(result.encoderFormat, hwPixelFormat());
        ASSERT_GT(result.inputFrames, 0);
        ASSERT_EQ(result.outputFrames, result.inputFrames);
        ASSERT_EQ(result.decodedFrames, result.outputFrames);
    }
}

// HEVC has only hardware encoders: without a device, open() fails instead of trying one.
TEST(FfmpegVideoTranscoder, HevcWithoutHardwareFails)
{
    QnFfmpegVideoTranscoder::Config config;
    config.targetCodecId = AV_CODEC_ID_HEVC;
    config.sourceResolution = QSize(1920, 1080);
    QnFfmpegVideoTranscoder transcoder(config, nullptr);
    ASSERT_FALSE(transcoder.open(getVideoData()));
}

// Run manually: NX_TRANSCODING_BENCHMARK_FILE=<h264 file> --gtest_also_run_disabled_tests.
TEST(FfmpegVideoTranscoder, DISABLED_HardwareBenchmark)
{
    const char* const fileName = std::getenv("NX_TRANSCODING_BENCHMARK_FILE");
    if (!fileName)
        GTEST_SKIP() << "NX_TRANSCODING_BENCHMARK_FILE is not set";
    const QByteArray media = readFile(fileName);
    ASSERT_FALSE(media.isEmpty());

    QnFfmpegVideoTranscoder::Config config;
    config.targetCodecId = AV_CODEC_ID_H264;
    config.outputResolutionLimit = QSize(0, 360);
    config.useMultiThreadEncode = true;
    config.decoderConfig.mtDecodePolicy = MultiThreadDecodePolicy::enabled;

    for (const bool hardware: {false, hasHwDevice()})
    {
        const HwAcceleration hwAcceleration(hardware);
        const auto cpuStart = cpuTime();
        const auto wallStart = std::chrono::steady_clock::now();
        const auto result = transcode(media, config);
        const auto wall = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - wallStart);
        std::cout << (hardware ? "hardware" : "software") << ": " << result.inputFrames << " -> "
                  << result.outputFrames << " frames, " << result.outputSize.width() << "x"
                  << result.outputSize.height() << ", wall " << wall.count() << " ms, CPU "
                  << (cpuTime() - cpuStart).count() << " ms" << std::endl;
        ASSERT_EQ(result.outputFrames, result.inputFrames);
    }
}
