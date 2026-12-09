// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "video_encoder.h"

extern "C" {
#include <libavutil/hwcontext.h>
} // extern "C"

#include <nx/media/ffmpeg/av_options.h>
#include <nx/media/ffmpeg/ffmpeg_utils.h>
#include <nx/media/ffmpeg/old_api.h>
#include <nx/utils/log/log.h>
#include <transcoding/transcoding_utils.h>

namespace nx::transcoding {

namespace {

// Such as h264_vaapi or hevc_nvenc.
std::string hardwareEncoderName(AVCodecID codecId, const AVBufferRef* device)
{
    return std::string(avcodec_get_name(codecId)) + hwBackend(device).encoderSuffix;
}

} // namespace

VideoEncoder::~VideoEncoder()
{
    close();
}

void VideoEncoder::close()
{
    avcodec_free_context(&m_context);
}

bool VideoEncoder::open(
    AVCodecID codecId, const QSize& size, AVBufferRef* device, const Configure& configure)
{
    close();
    if (device
        && (codecId == AV_CODEC_ID_H264
            || codecId == AV_CODEC_ID_HEVC
            // D3D12VA AV1 opens on Intel, then fails at the first P-frame, too late to fall back.
            || (codecId == AV_CODEC_ID_AV1 && hwBackend(device).type != AV_HWDEVICE_TYPE_D3D12VA)))
    {
        const std::string name = hardwareEncoderName(codecId, device);
        if (const AVCodec* codec = avcodec_find_encoder_by_name(name.c_str());
            codec && openCodec(codec, size, device, configure))
        {
            return true;
        }
        NX_WARNING(this, "Unable to open %1, encoding in software", name);
    }

    // Hardware encoders are listed after the software ones, so a hardware one here means there
    // is no software encoder, and it can't be opened without a device.
    const AVCodec* codec = avcodec_find_encoder(codecId);
    if (!codec || (codec->capabilities & AV_CODEC_CAP_HARDWARE))
    {
        NX_WARNING(this, "No software encoder for codec %1", codecId);
        return false;
    }
    return openCodec(codec, size, /*device*/ nullptr, configure);
}

bool VideoEncoder::canEncode(AVBufferRef* device, AVCodecID codecId)
{
    const auto configure = [](AVCodecContext* context, nx::media::ffmpeg::AvOptions&)
    {
        context->time_base = {1, 25};
    };
    const std::string name = hardwareEncoderName(codecId, device);
    const AVCodec* codec = avcodec_find_encoder_by_name(name.c_str());
    VideoEncoder encoder;
    return codec && encoder.openCodec(codec, QSize(256, 256), device, configure);
}

bool VideoEncoder::openCodec(
    const AVCodec* codec, const QSize& size, AVBufferRef* device, const Configure& configure)
{
    close();
    m_context = avcodec_alloc_context3(codec);
    if (!m_context)
        return false;

    m_context->width = size.width();
    m_context->height = size.height();
    m_context->pix_fmt = AV_PIX_FMT_YUV420P;
    // FFmpeg rejects frames of another format than the encoder's, so not the deprecated YUVJ.
    if (codec->id == AV_CODEC_ID_MJPEG)
        m_context->color_range = AVCOL_RANGE_JPEG;
    if (device)
    {
        m_context->pix_fmt = hwBackend(device).pixelFormat;
        m_context->max_b_frames = 0;
        m_context->hw_frames_ctx = av_hwframe_ctx_alloc(device);
        if (!m_context->hw_frames_ctx)
        {
            close();
            return false;
        }
        auto frames = (AVHWFramesContext*) m_context->hw_frames_ctx->data;
        frames->format = m_context->pix_fmt;
        frames->sw_format = AV_PIX_FMT_NV12;
        frames->width = size.width();
        frames->height = size.height();
        if (const int status = av_hwframe_ctx_init(m_context->hw_frames_ctx); status < 0)
        {
            NX_WARNING(this,
                "Unable to init encoder frames: %1",
                nx::media::ffmpeg::avErrorToString(status));
            close();
            return false;
        }
    }

    nx::media::ffmpeg::AvOptions options;
    configure(m_context, options);
    // Holds one frame back, as VAAPI does. With less, NVENC waits for each frame, at half the
    // throughput; by default it holds three.
    if (device && hwBackend(device).type == AV_HWDEVICE_TYPE_CUDA)
        options.set("delay", 2, 0);
    if (const int status = avcodec_open2(m_context, codec, options); status < 0)
    {
        NX_WARNING(this,
            "Unable to open encoder %1: %2",
            codec->name,
            nx::media::ffmpeg::avErrorToString(status));
        close();
        return false;
    }
    NX_DEBUG(this, "Encoding with %1", codec->name);
    return true;
}

CLVideoDecoderOutputPtr VideoEncoder::toEncoderMemory(const CLVideoDecoderOutputPtr& frame) const
{
    if (!isHardware())
    {
        if (!frame->hw_frames_ctx)
            return frame;
        auto result = frame->toSystemMemory();
        if (result && result->format != m_context->pix_fmt)
            result = result->scaled(result->size(), m_context->pix_fmt);
        return result;
    }

    const QSize size(m_context->width, m_context->height);
    // Such as a decoder's, which may be 10-bit or of another size.
    if (frame->hw_frames_ctx
        && ((AVHWFramesContext*) frame->hw_frames_ctx->data)->sw_format == AV_PIX_FMT_NV12
        && frame->size() == size)
    {
        return frame;
    }

    auto source = frame->hw_frames_ctx ? frame->toSystemMemory() : frame;
    if (source && (source->format != AV_PIX_FMT_NV12 || source->size() != size))
        source = source->scaled(size, AV_PIX_FMT_NV12);
    if (!source)
        return {};

    CLVideoDecoderOutputPtr result(new CLVideoDecoderOutput());
    if (const int status = av_hwframe_get_buffer(m_context->hw_frames_ctx, result.data(), 0);
        status < 0)
    {
        NX_WARNING(this,
            "Unable to allocate a frame on the device: %1",
            nx::media::ffmpeg::avErrorToString(status));
        return {};
    }
    if (const int status = av_hwframe_transfer_data(result.data(), source.data(), 0); status < 0)
    {
        NX_WARNING(this,
            "Unable to upload a frame to the device: %1",
            nx::media::ffmpeg::avErrorToString(status));
        return {};
    }
    result->assignMiscData(frame.data());
    return result;
}

int VideoEncoder::encode(const CLVideoDecoderOutputPtr& frame, AVPacket* packet, int* gotPacket)
{
    *gotPacket = 0;
    CLVideoDecoderOutputPtr input;
    if (frame)
    {
        input = toEncoderMemory(frame);
        if (!input)
            return 0; //< Drop the frame, as the filters do when they fail.
    }
    return nx::media::ffmpeg::old_api::encode(m_context, packet, input.data(), gotPacket);
}

} // namespace nx::transcoding
