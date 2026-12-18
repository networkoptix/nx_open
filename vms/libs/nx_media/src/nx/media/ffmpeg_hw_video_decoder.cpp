// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "ffmpeg_hw_video_decoder.h"

#include <atomic>
#include <chrono>

#include <QtGui/rhi/qrhi.h>
#include <QtMultimedia/QVideoFrameFormat>

#include <nx/build_info.h>
#include <nx/media/annexb_to_mp4.h>
#include <nx/media/avframe_memory_buffer.h>
#include <nx/media/ffmpeg/hw_video_api.h>
#include <nx/media/ffmpeg/hw_video_decoder.h>
#include <nx/media/h264_utils.h>
#include <nx/media/pixel_format_converter.h>
#include <nx/media/utils.h>
#include <nx/media/video_frame.h>
#include <nx/utils/log/log.h>
#include <nx/utils/scope_guard.h>

namespace nx::media {

namespace {

// Process-wide back-off for hardware video decoder allocation failures.
//
// When the device runs out of HW codec slots (Android ResourceManager reports C2_NO_MEMORY /
// "Failed to query component interface for required system resources"), two feedback loops drive
// a retry storm that freezes or stutters the UI:
//
//  1. Stream-parameter changes (RTSP reconnects, periodic SPS/PPS refresh, bandwidth-driven
//     resolution switches) cause SeamlessVideoDecoder to re-enable HW acceleration and recreate
//     the decoder. Under exhaustion every such event immediately fails and falls back to SW,
//     but the next parameter change retriggers the whole cycle - producing hundreds of
//     codec create/destroy pairs per minute for a static layout.
//
//  2. Layout scrolling brings new cameras into view, each starting a fresh SeamlessVideoDecoder
//     with HW enabled. Without a back-off every new camera spends time failing HW init before
//     reaching SW, introducing per-camera latency that accumulates into visible jank.
//
// While armed, isTemporarilyUnavailable() makes the registry route new decoders to SW; it does
// not affect isCompatible(), i.e. the one-shot stream quality choice. The cooldown is short, so
// HW is re-probed once the load drops; releasing the last live HW decoder ends it immediately.
constexpr std::chrono::milliseconds kHardwareExhaustionCooldown(5000);

/** Steady clock time (ms) until which HW decoders are not created; 0 means no back-off. */
std::atomic<int64_t> g_hardwareAvailableAtMs{0};

/** Decoders currently holding a HW codec; the back-off ends when the last one is released. */
std::atomic<int> g_liveHardwareDecoders{0};

int64_t steadyNowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

void noteHardwareDecoderFailure()
{
    g_hardwareAvailableAtMs.store(
        steadyNowMs() + kHardwareExhaustionCooldown.count(), std::memory_order_relaxed);
}

void noteHardwareDecoderAcquired()
{
    ++g_liveHardwareDecoders;
    g_hardwareAvailableAtMs.store(0, std::memory_order_relaxed);
}

void noteHardwareDecoderReleased()
{
    if (--g_liveHardwareDecoders == 0)
        g_hardwareAvailableAtMs.store(0, std::memory_order_relaxed);
}

AVHWDeviceType deviceTypeFromRhi(QRhi* rhi)
{
    if (!rhi)
    {
        // VideoToolbox does not require an external GPU context (AVHWDeviceContext.hwctx is always
        // null for VideoToolbox), so it can be used even without an RHI instance.
#if defined(Q_OS_APPLE)
        return AV_HWDEVICE_TYPE_VIDEOTOOLBOX;
#else
        return AV_HWDEVICE_TYPE_NONE;
#endif
    }

    switch (rhi->backend())
    {
        case QRhi::Implementation::D3D11:
            return AV_HWDEVICE_TYPE_D3D11VA;
        case QRhi::Implementation::D3D12:
            return AV_HWDEVICE_TYPE_D3D12VA;
        case QRhi::Implementation::Metal:
            return AV_HWDEVICE_TYPE_VIDEOTOOLBOX;
        case QRhi::Vulkan:
            if (nx::build_info::isAndroid())
                return AV_HWDEVICE_TYPE_MEDIACODEC;
            return AV_HWDEVICE_TYPE_VULKAN;
        case QRhi::Implementation::OpenGLES2:
            if (nx::build_info::isAndroid())
                return AV_HWDEVICE_TYPE_MEDIACODEC;
            if (nx::build_info::isLinux())
                return AV_HWDEVICE_TYPE_VAAPI;
            [[fallthrough]];
        default:
            return AV_HWDEVICE_TYPE_NONE;
    }
}

}

class FfmpegHwVideoDecoder::Private
{
public:
    Private(QRhi* rhi): initialized(false), rhi(rhi)
    {
    }

    ~Private()
    {
        if (decoder)
            closeCodecContext();
        if (countedAsHardware)
            noteHardwareDecoderReleased();
    }

    void initContext(const QnConstCompressedVideoDataPtr& frame)
    {
        if (!frame || !frame->isKeyFrame())
            return;

        QSize frameSize(frame->width, frame->height);

        if (!nx::media::ffmpeg::HwVideoDecoder::isCompatible(
            frame->compressionType,
            frameSize,
            /*allowHardwareAcceleration*/ true))
        {
            NX_WARNING(this, "Decoder is not compatible with codec %1 resolution %2x%3",
                frame->compressionType, frame->width, frame->height);
            return;
        }

        NX_INFO(this, "Initializing decoder for codec %1 resolution %2x%3...",
            frame->compressionType, frame->width, frame->height);

        AVHWDeviceType hwType = deviceTypeFromRhi(rhi);

        auto api = VideoApiRegistry::instance()->get(hwType);

        // Unlike HwVideoDecoderOldPlayer, this decoder uses the raw QRhi on its thread without
        // RhiReference, so the destruction of the QRhi after a graphics device loss is not
        // handled, and the frames are checked only by the QRhi address (see isSameRhi()).
        std::shared_ptr<VideoApiDecoderData> data;
        if (api)
            data = api->createDecoderData(rhi, frameSize);

        std::unique_ptr<nx::media::ffmpeg::AvOptions> options;
        nx::media::ffmpeg::HwVideoDecoder::InitFunc initFunc;
        std::string device;

        if (!api)
        {
            NX_DEBUG(this, "Switching to FFmpeg SW video decoder");
            hwType = AV_HWDEVICE_TYPE_NONE;
            initFunc = {};
        }
        else
        {
            initFunc = api->initFunc(rhi, data);
            options = api->options(rhi);
            device = api->device(rhi);
        }

        decoder = std::make_unique<nx::media::ffmpeg::HwVideoDecoder>(
            hwType,
            /* metrics */ nullptr,
            device,
            std::move(options),
            initFunc);
        decoderData = data;
        videoApi = api;
    }

    void closeCodecContext()
    {
        frameSize = {};
        decoder.reset();
        decoderData.reset();
    }

    std::unique_ptr<nx::media::ffmpeg::HwVideoDecoder> decoder;
    std::shared_ptr<VideoApiDecoderData> decoderData;
    AnnexbToMp4 m_annexbToMp4;

    bool initialized = false;
    QSize frameSize;

    /** Set once the decoder has proven to hold a HW codec, see noteHardwareDecoderAcquired(). */
    bool countedAsHardware = false;

    QRhi* rhi = nullptr;
    VideoApiRegistry::Entry* videoApi = nullptr;

    /** Converts software output Qt cannot display directly to a supported format. */
    PixelFormatConverter converter;
};

FfmpegHwVideoDecoder::FfmpegHwVideoDecoder(
    const QSize& /*resolution*/,
    QRhi* rhi)
    :
    AbstractVideoDecoder(),
    d(new Private(rhi))
{
}

FfmpegHwVideoDecoder::~FfmpegHwVideoDecoder()
{
}

bool FfmpegHwVideoDecoder::isCompatible(
    const AVCodecID codec,
    const QSize& resolution,
    bool allowHardwareAcceleration)
{
    if (!allowHardwareAcceleration)
        return false;

    const auto maxSize = FfmpegHwVideoDecoder::maxResolution(codec);
    if (!maxSize.isEmpty()
        && (resolution.width() > maxSize.width() || resolution.height() > maxSize.height()))
    {
        return false;
    }

    return (bool) avcodec_find_decoder(codec);
}

QSize FfmpegHwVideoDecoder::maxResolution(const AVCodecID /*codec*/)
{
    return {8192, 8192};
}

bool FfmpegHwVideoDecoder::isTemporarilyUnavailable()
{
    return steadyNowMs() < g_hardwareAvailableAtMs.load(std::memory_order_relaxed);
}

bool FfmpegHwVideoDecoder::sendPacket(const QnConstCompressedVideoDataPtr& packet)
{
    auto compressedVideoData = packet;
    if (packet && nx::media::isAnnexb(packet.get()))
    {
        compressedVideoData = d->m_annexbToMp4.process(packet.get());
        if (!compressedVideoData)
        {
            NX_WARNING(this, "Decoding failed, cannot convert to MP4 format");
            return false;
        }
    }

    const bool firstPacket = !d->decoder;
    if (!d->decoder)
    {
        d->initContext(compressedVideoData);
        if (!d->decoder)
            return false;
    }

    const bool ok = d->decoder->sendPacket(compressedVideoData);

    if (d->videoApi)
    {
        if (d->decoder->consumeHardwareResourceFailed())
        {
            noteHardwareDecoderFailure();
        }
        else if (firstPacket && ok && d->decoder->hardwareDecoder())
        {
            d->countedAsHardware = true;
            noteHardwareDecoderAcquired();
        }
        // Natural SW fallback (codec has no HW path on this platform) does not arm the back-off.
    }

    return ok;
}

bool FfmpegHwVideoDecoder::receiveFrame(VideoFramePtr* decodedFrame)
{
    if (!d->decoder)
    {
        NX_WARNING(this, "Decoder is not initialized");
        return false;
    }

    CLVideoDecoderOutputPtr frameFromDecoder(new CLVideoDecoderOutput());
    if (!d->decoder->receiveFrame(&frameFromDecoder) || frameFromDecoder->format == -1)
    {
        const bool flushed = d->decoder->getLastDecodeResult() == 0;
        if (flushed)
            decodedFrame->reset();
        return flushed;
    }

    const qint64 startTimeMs = frameFromDecoder->pts == DATETIME_INVALID
        ? DATETIME_INVALID
        : frameFromDecoder->pts / 1000; //< Convert usec to msec.

    const auto pixelFormat = static_cast<AVPixelFormat>(frameFromDecoder->format);

    const bool isHW = d->videoApi && d->decoder->hardwareDecoder();

    if (isHW)
    {
        *decodedFrame = d->videoApi->makeFrame(frameFromDecoder.get(), d->decoderData);
        if (*decodedFrame && (*decodedFrame)->isValid())
            return true;

        // An invalid hardware frame must be reported as failure so the caller can fall back.
        NX_DEBUG(this, "Hardware decoder produced an unusable frame");
        decodedFrame->reset();
        return false;
    }
    else if (AvFrameMemoryBuffer::toQtPixelFormat(pixelFormat) != QVideoFrameFormat::Format_Invalid)
    {
        // Software frame format.

        auto videoFrame = std::make_shared<VideoFrame>(
            std::make_unique<CLVideoDecoderOutputMemBuffer>(frameFromDecoder));
        videoFrame->setStartTime(startTimeMs);
        *decodedFrame = videoFrame;
        return true;
    }

    // Software frame in a format Qt cannot display directly: convert it instead of dropping it.
    AVFrame* converted = d->converter.toYuv420p(frameFromDecoder.get());
    if (!converted)
        return false;

    auto videoFrame = std::make_shared<VideoFrame>(
        std::make_unique<AvFrameMemoryBuffer>(converted, /*ownsFrame*/ true));
    videoFrame->setStartTime(startTimeMs);
    *decodedFrame = videoFrame;
    return true;
}

int FfmpegHwVideoDecoder::currentFrameNumber() const
{
    if (!d->decoder)
        return -1;

    return d->decoder->currentFrameNumber();
}

AbstractVideoDecoder::Capabilities FfmpegHwVideoDecoder::capabilities() const
{
    if (d->decoder && !d->decoder->hardwareDecoder())
        return Capability::noCapability;

    return Capability::hardwareAccelerated;
}

} // namespace nx::media
