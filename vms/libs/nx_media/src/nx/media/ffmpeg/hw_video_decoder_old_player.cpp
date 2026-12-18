// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "hw_video_decoder_old_player.h"

#include <chrono>
#include <map>
#include <mutex>

#include <QtGui/rhi/qrhi.h>

#include <nx/build_info.h>
#include <nx/media/ffmpeg/hw_video_decoder.h>
#include <nx/media/media_fwd.h>
#include <nx/media/utils.h>
#include <nx/media/video_frame.h>
#include <nx/utils/log/log.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/dict.h>
#include <libavutil/hwcontext.h>
#include <libavutil/mem.h>
} // extern "C"

#include "hw_video_api.h"
#include "texture_helper.h"

namespace nx::media {

namespace {

/**
 * Process-wide back-off for hardware video decoder failures, similar to the one in
 * FfmpegHwVideoDecoder (MOBILE-3198).
 *
 * When a HW device can not be created (e.g. VAAPI on a machine without a working VA driver),
 * HwVideoDecoder silently falls back to software decoding. Without a back-off every new decoder
 * (e.g. on every showreel layout switch) tries to create the device again, which loads and unloads
 * the driver, takes time and leaks memory in some drivers. While the back-off is armed for a
 * device, new decoders for it go directly to SW. The device is re-probed after the cooldown.
 */
class HwDeviceBackOff
{
public:
    using Clock = std::chrono::steady_clock;

    static constexpr std::chrono::seconds kCooldown{60};

    bool isActive(const std::string& key) const
    {
        std::lock_guard lock(m_mutex);
        const auto it = m_unavailableUntil.find(key);
        return it != m_unavailableUntil.end() && Clock::now() < it->second;
    }

    void noteFailure(const std::string& key)
    {
        std::lock_guard lock(m_mutex);
        m_unavailableUntil[key] = Clock::now() + kCooldown;
    }

    void noteSuccess(const std::string& key)
    {
        std::lock_guard lock(m_mutex);
        m_unavailableUntil.erase(key);
    }

private:
    mutable std::mutex m_mutex;
    std::map<std::string, Clock::time_point> m_unavailableUntil;
};

HwDeviceBackOff& hwDeviceBackOff()
{
    static HwDeviceBackOff instance;
    return instance;
}

std::string hwDeviceKey(AVHWDeviceType type,
    const std::string& device,
    nx::media::ffmpeg::AvOptions* options,
    AVCodecID codec)
{
    std::string optionsString;
    if (options && options->get())
    {
        char* buffer = nullptr;
        if (av_dict_get_string(options->get(), &buffer, '=', ':') >= 0 && buffer)
            optionsString = buffer;
        av_freep(&buffer);
    }

    const char* typeName = av_hwdevice_get_type_name(type);
    return std::string(typeName ? typeName : "none") + "|" + device + "|" + optionsString + "|"
        + std::to_string((int) codec);
}

AVHWDeviceType deviceTypeFromRhi(QRhi* rhi)
{
    switch (rhi->backend())
    {
        case QRhi::Implementation::D3D11:
            return AV_HWDEVICE_TYPE_D3D11VA;
        case QRhi::Implementation::D3D12:
            return AV_HWDEVICE_TYPE_D3D12VA;
        case QRhi::Implementation::Metal:
            return AV_HWDEVICE_TYPE_VIDEOTOOLBOX;
        case QRhi::Vulkan:
            return AV_HWDEVICE_TYPE_VULKAN;
        case QRhi::Implementation::OpenGLES2:
            if (nx::build_info::isLinux())
                return AV_HWDEVICE_TYPE_VAAPI;
            [[fallthrough]];
        default:
            return AV_HWDEVICE_TYPE_NONE;
    }
}

int getHwDataIndex(const AVFrame* frame)
{
    switch (frame->format)
    {
        case AV_PIX_FMT_MEDIACODEC:
        case AV_PIX_FMT_VIDEOTOOLBOX:
        case AV_PIX_FMT_VAAPI:
            return 3;
        default:
            return 0;
    }
}

class VideoFrameAdapter: public AbstractVideoSurface
{
public:
    VideoFrameAdapter(
        const nx::media::VideoFramePtr& frame,
        std::weak_ptr<nx::media::ffmpeg::HwVideoDecoder> decoder)
        :
        m_frame(frame),
        m_decoder(decoder)
    {
    }

    ~VideoFrameAdapter()
    {
    }

    virtual AVFrame lockFrame() override
    {
        AVFrame result;
        memset(&result, 0, sizeof(AVFrame));
        return result;
    }

    virtual void unlockFrame() override
    {
    }

    virtual SurfaceType type() override { return SurfaceType::VideoFrame; }

    virtual QVideoFrame* frame() override { return m_frame.get(); }

private:
    nx::media::VideoFramePtr m_frame;
    std::weak_ptr<nx::media::ffmpeg::HwVideoDecoder> m_decoder;
};

} // namespace

bool HwVideoDecoderOldPlayer::isSupported(const QnConstCompressedVideoDataPtr& data)
{
    QSize size = nx::media::getFrameSize(data.get());
    if (!size.isValid())
    {
        NX_ERROR(NX_SCOPE_TAG, "Failed to check compatibility, frame size unknown");
        return false;
    }

    if (!nx::media::ffmpeg::HwVideoDecoder::isCompatible(data->compressionType, size, true))
        return false;

    if (!data->isKeyFrame())
    {
        NX_ERROR(NX_SCOPE_TAG,
            "Failed to check FFmpeg HW decoder compatibility, input frame is not a key frame");
        return false;
    }

    return true;
}

int HwVideoDecoderOldPlayer::m_instanceCount = 0;

int HwVideoDecoderOldPlayer::instanceCount()
{
    return m_instanceCount;
}

HwVideoDecoderOldPlayer::HwVideoDecoderOldPlayer(std::shared_ptr<RhiReference> rhiReference):
    m_rhiReference(std::move(rhiReference))
{
    ++m_instanceCount;
}

HwVideoDecoderOldPlayer::~HwVideoDecoderOldPlayer()
{
    --m_instanceCount;
}

bool HwVideoDecoderOldPlayer::decode(
    const QnConstCompressedVideoDataPtr& data, CLVideoDecoderOutputPtr* const outFramePtr)
{
    if (!outFramePtr || !outFramePtr->data())
    {
        NX_ERROR(this, "Empty output frame provided");
        return false;
    }

    // The frames decoded for a destroyed QRhi can not be rendered with a new one.
    if (!m_rhiReference || !m_rhiReference->isValid())
        return handleDestroyedRhi();

    if (data)
    {
        m_lastFlags = data->flags;
        if (!m_impl && !m_rhiReference->access([&](QRhi* rhi) { createDecoder(rhi, data); }))
        {
            return handleDestroyedRhi();
        }
    }

    if (!m_impl)
    {
        NX_DEBUG(this, "There is no decoder to flush frames");
        return false;
    }

    bool decoded = false;
    if (m_decoderUsesRhiDevice)
    {
        // The graphics device of the QRhi is destroyed with the QRhi, which waits for decoding.
        if (!m_rhiReference->access(
                [&](QRhi* /*rhi*/) { decoded = m_impl->decode(data, outFramePtr); }))
        {
            return handleDestroyedRhi();
        }
    }
    else
    {
        // The decoder has its own graphics device, and the decoder data keeps references to the
        // one of the QRhi, so decoding does not delay the QRhi destruction.
        decoded = m_impl->decode(data, outFramePtr);
    }

    if (!decoded)
    {
        m_lastStatus = m_impl->getLastDecodeResult();
        if (m_lastStatus < 0)
        {
            NX_WARNING(this, "Failed to decode frame");
            notePendingHwDeviceResult(/*success*/ false);
            m_decoderData.reset();
            m_impl.reset();
        }
        return false;
    }

    const int hwIndex = getHwDataIndex((*outFramePtr).get());
    if ((*outFramePtr)->width <= 0 || (*outFramePtr)->height <= 0 || !(*outFramePtr)->data[hwIndex])
        return false;

    m_lastStatus = 0;

    // HwVideoDecoder falls back to SW silently, so the first decoded frame shows whether the HW
    // device was created.
    notePendingHwDeviceResult(/*success*/ (bool) (*outFramePtr)->hw_frames_ctx);

    if ((*outFramePtr)->hw_frames_ctx)
    {
        const auto frame = (*outFramePtr).get();

        auto api = VideoApiRegistry::instance()->get(frame);
        const auto pixelFormat = nx::media::toQtPixelFormat(frame);
        if (!api || (pixelFormat == QVideoFrameFormat::Format_Invalid && m_isHW))
        {
            NX_WARNING(this, "HW pixel format %1 is not supported", getFormat(frame));
            m_decoderData.reset();
            m_impl.reset();
            m_isHW = false;
            return decode(data, outFramePtr);
        }

        nx::media::VideoFramePtr result = api->makeFrame(frame, m_decoderData);

        if (!result)
        {
            NX_WARNING(this, "Failed to wrap ffmpeg frame as QVideoFrame");
            return false;
        }

        (*outFramePtr)->flags = m_lastFlags | QnAbstractMediaData::MediaFlags_HWDecodingUsed;
        auto suraceFrame = std::make_unique<VideoFrameAdapter>(result, m_impl);
        (*outFramePtr)->attachVideoSurface(std::move(suraceFrame));
    }
    return true;
}

void HwVideoDecoderOldPlayer::createDecoder(QRhi* rhi, const QnConstCompressedVideoDataPtr& data)
{
    m_resolution = nx::media::getFrameSize(data.get());

    NX_DEBUG(this, "Create FFmpeg HW video decoder: %1", m_resolution);

    AVHWDeviceType hwType = deviceTypeFromRhi(rhi);
    auto api = VideoApiRegistry::instance()->get(hwType);

    std::shared_ptr<VideoApiDecoderData> decoderData;
    if (api)
        decoderData = api->createDecoderData(rhi, m_resolution);
    if (decoderData)
        decoderData->setRhiReference(m_rhiReference);

    std::unique_ptr<nx::media::ffmpeg::AvOptions> options;
    nx::media::ffmpeg::HwVideoDecoder::InitFunc initFunc;
    std::string device;

    if (m_lastStatus != 0 || !m_isHW || !api)
    {
        NX_DEBUG(this, "Switching to FFmpeg SW video decoder, status: %1", m_lastStatus);
        hwType = AV_HWDEVICE_TYPE_NONE;
        initFunc = {};
    }
    else
    {
        initFunc = api->initFunc(rhi, decoderData);
        options = api->options(rhi);
        device = api->device(rhi);

        // Devices with custom initialization are created by the client itself.
        if (!initFunc)
        {
            const auto key = hwDeviceKey(hwType, device, options.get(), data->compressionType);
            if (hwDeviceBackOff().isActive(key))
            {
                NX_DEBUG(this,
                    "Switching to FFmpeg SW video decoder, HW device %1 has recently failed",
                    key);
                hwType = AV_HWDEVICE_TYPE_NONE;
                options.reset();
                device.clear();
            }
            else
            {
                m_pendingHwDeviceKey = key;
            }
        }
    }

    m_decoderUsesRhiDevice = api && hwType != AV_HWDEVICE_TYPE_NONE && api->usesRhiDevice();

    m_impl = std::make_shared<nx::media::ffmpeg::HwVideoDecoder>(hwType,
        /* metrics */ nullptr,
        device,
        std::move(options),
        initFunc);

    m_impl->setMultiThreadDecodePolicy(m_mtDecodingPolicy);
    m_decoderData = decoderData;
}

bool HwVideoDecoderOldPlayer::handleDestroyedRhi()
{
    NX_WARNING(this,
        "QRhi is destroyed (e.g. after a graphics device loss), the decoder must be recreated");

    // The frames decoded so far keep the decoder data, so they remain valid. A negative status
    // makes the owner recreate the decoder with the current QRhi.
    m_decoderData.reset();
    m_impl.reset();
    m_lastStatus = AVERROR(ENODEV);
    return false;
}

void HwVideoDecoderOldPlayer::notePendingHwDeviceResult(bool success)
{
    if (m_pendingHwDeviceKey.empty())
        return;

    if (success)
    {
        hwDeviceBackOff().noteSuccess(m_pendingHwDeviceKey);
    }
    else
    {
        NX_DEBUG(this,
            "HW device %1 failed, it will not be used for %2 s",
            m_pendingHwDeviceKey,
            HwDeviceBackOff::kCooldown.count());
        hwDeviceBackOff().noteFailure(m_pendingHwDeviceKey);
    }

    m_pendingHwDeviceKey.clear();
}

bool HwVideoDecoderOldPlayer::resetDecoder(const QnConstCompressedVideoDataPtr& /*data*/)
{
    NX_DEBUG(this, "Reset decoder");
    m_decoderData.reset();
    m_impl.reset();
    m_pendingHwDeviceKey.clear();
    return true;
}

int HwVideoDecoderOldPlayer::getWidth() const
{
    return m_resolution.width();
}

int HwVideoDecoderOldPlayer::getHeight() const
{
    return m_resolution.height();
}

AVCodecID HwVideoDecoderOldPlayer::codec() const
{
    return m_impl ? m_impl->codec() : AV_CODEC_ID_NONE;
}

bool HwVideoDecoderOldPlayer::hardwareDecoder() const
{
    return true;
}

double HwVideoDecoderOldPlayer::getSampleAspectRatio() const
{
    // TODO
    return 1.0;
}

void HwVideoDecoderOldPlayer::setLightCpuMode(DecodeMode /*val*/)
{
    // TODO
}

void HwVideoDecoderOldPlayer::setMultiThreadDecodePolicy(
    MultiThreadDecodePolicy mtDecodingPolicy)
{
    if (m_impl)
        m_impl->setMultiThreadDecodePolicy(mtDecodingPolicy);
    m_mtDecodingPolicy = mtDecodingPolicy;
}

} // namespace nx::media
