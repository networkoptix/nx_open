// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QHash>
#include <QtGui/rhi/qrhi.h>

#include <nx/media/ffmpeg/hw_video_decoder.h>
#include <nx/media/media_fwd.h>
#include <nx/media/rhi_reference.h>

extern "C" {
#include <libavutil/hwcontext.h>
} // extern "C"

struct AVFrame;

namespace nx::media {

class VideoApiDecoderData
{
public:
    VideoApiDecoderData(QRhi* rhi): m_rhi(rhi) {}
    virtual ~VideoApiDecoderData() = default;

    QRhi* rhi() const { return m_rhi; }

    /** The reference to rhi(), when the decoder uses the QRhi of another thread. */
    void setRhiReference(std::shared_ptr<RhiReference> reference)
    {
        m_rhiReference = std::move(reference);
    }

    std::shared_ptr<RhiReference> rhiReference() const { return m_rhiReference; }

private:
    QRhi* const m_rhi;
    std::shared_ptr<RhiReference> m_rhiReference;
};

/**
 * Whether the frames decoded for decoderRhi can be mapped to textures of rhi. After a graphics
 * device loss the QRhi of the decoder is destroyed, and a new one may get its address, which only
 * the reference detects. Without the reference (FfmpegHwVideoDecoder uses a raw QRhi) only the
 * addresses are compared.
 */
inline bool isSameRhi(const QRhi& rhi,
    const QRhi* decoderRhi,
    const std::shared_ptr<RhiReference>& decoderRhiReference)
{
    return &rhi == decoderRhi && (!decoderRhiReference || decoderRhiReference->refersTo(&rhi));
}

class NX_MEDIA_API VideoApiRegistry
{
    VideoApiRegistry();
public:
    class Entry
    {
    public:
        virtual ~Entry() = default;

        virtual AVHWDeviceType deviceType() const = 0;
        virtual nx::media::VideoFramePtr makeFrame(
            const AVFrame* frame,
            std::shared_ptr<VideoApiDecoderData> decoderData) const = 0;
        virtual nx::media::ffmpeg::HwVideoDecoder::InitFunc initFunc(
            [[maybe_unused]] QRhi* rhi,
            [[maybe_unused]] std::shared_ptr<VideoApiDecoderData>decoderData) const
        {
            return {};
        }
        /** Whether the decoder decodes on the graphics device of the QRhi, not on its own one. */
        virtual bool usesRhiDevice() const { return false; }
        virtual std::unique_ptr<nx::media::ffmpeg::AvOptions> options(QRhi*) const { return {}; }
        virtual std::string device(QRhi*) const { return {}; }
        virtual std::shared_ptr<VideoApiDecoderData> createDecoderData(QRhi*, const QSize&) const
        {
            return {};
        }
    };

public:
    static VideoApiRegistry* instance();

    VideoApiRegistry::Entry* get(AVHWDeviceType deviceType);
    VideoApiRegistry::Entry* get(const AVFrame* frame);

    static void enableLegacyMediaCodec();

private:
    void add(VideoApiRegistry::Entry* entry);
    QHash<AVHWDeviceType, Entry*> m_entries;
    static bool useLegacyMediaCodec;
};

#if defined(Q_OS_APPLE)
    VideoApiRegistry::Entry* getVideoToolboxApi();
#elif defined(Q_OS_WIN)
    VideoApiRegistry::Entry* getD3D11Api();
    VideoApiRegistry::Entry* getD3D12Api();
#elif defined(Q_OS_ANDROID)
    VideoApiRegistry::Entry* getMediaCodecApi();
    VideoApiRegistry::Entry* getNdkMediaCodecApi();
#elif defined(Q_OS_LINUX) && defined(__x86_64__)
    VideoApiRegistry::Entry* getVaApiApi();
#endif

#if QT_CONFIG(vulkan) && !defined(Q_OS_ANDROID)
    VideoApiRegistry::Entry* getVulkanApi();
#endif

} // namespace nx::media
