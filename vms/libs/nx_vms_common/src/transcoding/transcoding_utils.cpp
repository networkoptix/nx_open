// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "transcoding_utils.h"

#include <array>
#include <atomic>
#include <charconv>

#if defined(_WIN32)
    #include <dxgi.h>
    #include <wrl/client.h>
#endif

#if defined(__linux__) && !defined(__ANDROID__)
    #include <dlfcn.h>

    #include <filesystem>
    #include <optional>
#endif

#include <core/resource/camera_media_stream_info.h>
#include <core/resource/camera_resource.h>
#include <nx/codec/h263/h263_utils.h>
#include <nx/fusion/serialization/json.h>
#include <nx/media/codec_parameters.h>
#include <nx/media/ffmpeg/ffmpeg_utils.h>
#include <nx/media/ffmpeg_helper.h>
#include <nx/streaming/abstract_stream_data_provider.h>
#include <nx/utils/log/log.h>
#include <nx/utils/math/math.h>
#include <transcoding/video_encoder.h>

namespace nx::transcoding {

namespace {

constexpr int kWidthAlign = 16;
constexpr int kHeightAlign = 4;

std::atomic<bool> hwAccelerationEnabled = false;
std::string hwAccelerationDeviceSetting;

struct HwDevice
{
    AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;
    std::string name; //< FFmpeg's device string for the type.
};

int openHwDevice(const HwDevice& hwDevice, AVBufferRef** device)
{
    return av_hwdevice_ctx_create(device,
        hwDevice.type,
        hwDevice.name.empty() ? nullptr : hwDevice.name.c_str(),
        /*opts*/ nullptr,
        0);
}

#if defined(__linux__) && !defined(__ANDROID__)

bool encodes(const HwDevice& hwDevice)
{
    AVBufferRef* device = nullptr;
    const bool result = openHwDevice(hwDevice, &device) >= 0 && VideoEncoder::canEncode(device);
    av_buffer_unref(&device);
    return result;
}

// FFmpeg's default VAAPI device is the first render node that opens, even one whose VA driver
// doesn't encode, such as NVIDIA's next to an Intel GPU.
HwDevice findEncodingDevice()
{
    // NVIDIA first, the discrete GPU. GeForce drivers cap concurrent NVENC sessions; past the cap
    // HEVC fails, having no software encoder.
    std::vector<HwDevice> candidates{{AV_HWDEVICE_TYPE_CUDA, ""}};
    for (int i = 128; i < 136; ++i) //< The nodes FFmpeg tries.
        candidates.push_back({AV_HWDEVICE_TYPE_VAAPI, "/dev/dri/renderD" + std::to_string(i)});

    for (const auto& candidate: candidates)
    {
        if (encodes(candidate))
        {
            NX_INFO(NX_SCOPE_TAG,
                "Transcoding on %1 device \"%2\"",
                av_hwdevice_get_type_name(candidate.type),
                candidate.name);
            return candidate;
        }
    }
    NX_WARNING(NX_SCOPE_TAG, "No GPU encodes H.264");
    return {};
}

// CUDA numbers GPUs fastest first, not in bus order.
std::optional<int> cudaOrdinal(const std::string& pciAddress)
{
    void* library = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!library)
        return std::nullopt;
    const auto init = (int (*)(unsigned)) dlsym(library, "cuInit");
    const auto find = (int (*)(int*, const char*)) dlsym(library, "cuDeviceGetByPCIBusId");
    int ordinal = -1;
    // Not unloaded: FFmpeg loads it next, and unloading it after cuInit() is not safe.
    const bool found = init && find && init(0) == 0 && find(&ordinal, pciAddress.c_str()) == 0;
    return found ? std::optional(ordinal) : std::nullopt;
}

#elif defined(_WIN32)

// FFmpeg opens the default adapter for an index that doesn't exist.
bool adapterExists(const std::string& index)
{
    UINT i = 0;
    const char* end = index.data() + index.size();
    if (const auto [last, error] = std::from_chars(index.data(), end, i);
        error != std::errc() || last != end)
    {
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    return SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))
        && SUCCEEDED(factory->EnumAdapters(i, &adapter));
}

#endif

HwDevice configuredHwDevice()
{
#if defined(_WIN32)
    const std::string& adapter = hwAccelerationDeviceSetting;
    if (!adapter.empty() && !adapterExists(adapter))
    {
        NX_WARNING(NX_SCOPE_TAG, "No GPU adapter \"%1\"", adapter);
        return {};
    }
    return {AV_HWDEVICE_TYPE_D3D12VA, adapter};
#elif defined(__linux__) && !defined(__ANDROID__)
    const std::string& node = hwAccelerationDeviceSetting;
    if (node.empty())
        return findEncodingDevice();

    namespace fs = std::filesystem;
    std::error_code error; //< Not checked: a path that doesn't resolve is not NVIDIA's.
    const fs::path pciDevice = fs::canonical(
        fs::path("/sys/class/drm") / fs::canonical(node, error).filename() / "device", error);
    if (fs::canonical(pciDevice / "driver", error).filename() != "nvidia")
        return {AV_HWDEVICE_TYPE_VAAPI, node};

    if (const auto ordinal = cudaOrdinal(pciDevice.filename().string()))
        return {AV_HWDEVICE_TYPE_CUDA, std::to_string(*ordinal)};
    NX_WARNING(NX_SCOPE_TAG, "No CUDA device for %1 at %2", node, pciDevice.filename());
    return {};
#else
    return {};
#endif
}

// HEVC has no software encoder. Checked once, as the device is set once at startup.
bool deviceEncodesHevc()
{
    static const bool encodesHevc = []()
    {
        AVBufferRef* device = createHwDevice();
        const bool result = device && VideoEncoder::canEncode(device, AV_CODEC_ID_HEVC);
        av_buffer_unref(&device);
        return result;
    }();
    return encodesHevc;
}

} // namespace

const HwBackend& hwBackend(const AVBufferRef* device)
{
    static const HwBackend kCuda{
        AV_HWDEVICE_TYPE_CUDA, AV_PIX_FMT_CUDA, "_nvenc", "scale_cuda", "transpose_cuda"};
    static const HwBackend kD3d12{
        AV_HWDEVICE_TYPE_D3D12VA, AV_PIX_FMT_D3D12, "_d3d12va", "scale_d3d12", "transpose_d3d12"};
    static const HwBackend kVaapi{
        AV_HWDEVICE_TYPE_VAAPI, AV_PIX_FMT_VAAPI, "_vaapi", "scale_vaapi", "transpose_vaapi"};

    switch (((const AVHWDeviceContext*) device->data)->type)
    {
        case AV_HWDEVICE_TYPE_CUDA:
            return kCuda;
        case AV_HWDEVICE_TYPE_D3D12VA:
            return kD3d12;
        default:
            return kVaapi;
    }
}

bool useMultiThreadEncode(AVCodecID codec, QSize resolution)
{
    if (codec != AV_CODEC_ID_H263P && codec != AV_CODEC_ID_MJPEG)
    {
        // H263P and MJPEG codecs have bug for multi thread encoding in current ffmpeg version
        bool isAtom = getCPUString().toLower().contains(QLatin1String("atom"));
        if (isAtom || resolution.height() >= 1080)
            return true;
    }
    return false;
}

QRect roundRect(const QRect& srcRect)
{
    int left = qPower2Floor((unsigned) srcRect.left(), CL_MEDIA_ALIGNMENT);
    int top = qPower2Floor((unsigned) srcRect.top(), 2);

    int width = qPower2Ceil((unsigned) srcRect.width(), 16);
    int height = qPower2Ceil((unsigned) srcRect.height(), 2);

    return QRect(left, top, width, height);
}

QSize roundSize(const QSize& size)
{
    int width = qPower2Ceil((unsigned) size.width(), 16);
    int height = qPower2Ceil((unsigned) size.height(), 4);

    return QSize(width, height);
}

void setHwAccelerationEnabled(bool value)
{
    hwAccelerationEnabled = value;
}

bool isHwAccelerationEnabled()
{
    return hwAccelerationEnabled;
}

void setHwAccelerationDevice(const std::string& value)
{
    hwAccelerationDeviceSetting = value;
}

AVBufferRef* createHwDevice()
{
    // The setting is fixed before the first transcoder opens.
    static const HwDevice hwDevice = configuredHwDevice();
    if (hwDevice.type == AV_HWDEVICE_TYPE_NONE)
        return nullptr;

    const auto open = []()
    {
        AVBufferRef* device = nullptr;
        if (const int status = openHwDevice(hwDevice, &device); status < 0)
        {
            NX_WARNING(NX_SCOPE_TAG,
                "Unable to open %1 device \"%2\": %3",
                av_hwdevice_get_type_name(hwDevice.type),
                hwDevice.name,
                nx::media::ffmpeg::avErrorToString(status));
        }
        return device;
    };
    if (hwDevice.type != AV_HWDEVICE_TYPE_CUDA)
        return open();

    // Opening a CUDA device takes over 100 ms, several times the rest of a transcoder, so one is
    // kept for the process. Never freed: the driver releases it at exit.
    static AVBufferRef* const cudaDevice = open();
    return cudaDevice ? av_buffer_ref(cudaDevice) : nullptr;
}

AVCodecID findEncoderCodecId(const QString& codecName)
{
    QString codecLower = codecName.toLower();
    if (codecLower == "h263")
        codecLower = "h263p"; //< force using h263p codec

    const AVCodec* avCodec = avcodec_find_encoder_by_name(codecLower.toUtf8().constData());
    if (avCodec)
        return avCodec->id;

    // FFmpeg looks encoders up by their own name, not by the name of the codec they produce, and
    // for most codecs the two differ. Map the codec name a caller would naturally pass onto the
    // encoders that can produce it, best first.
    static const std::map<std::string, std::vector<std::string>> codecSubstitutesMap{
        {"h264", {"libopenh264"}},
        {"vp8", {"libvpx"}},
        {"vp9", {"libvpx-vp9"}},
    };
    // Only the hardware encoders are configured for these.
    static const std::map<QString, AVCodecID> kHardwareOnly{
        {"hevc", AV_CODEC_ID_HEVC}, {"h265", AV_CODEC_ID_HEVC}, {"av1", AV_CODEC_ID_AV1}};
    if (const auto it = kHardwareOnly.find(codecLower); it != kHardwareOnly.end()
        && isHwAccelerationEnabled()
        // Refused here, as at the first frame the response is already sent.
        && (it->second != AV_CODEC_ID_HEVC || deviceEncodesHevc()))
    {
        return it->second;
    }

    auto substitutes = codecSubstitutesMap.find(codecLower.toUtf8().constData());
    if (substitutes == codecSubstitutesMap.end())
        return AV_CODEC_ID_NONE;

    for(auto& substitute: substitutes->second)
    {
        avCodec = avcodec_find_encoder_by_name(substitute.c_str());
        if (avCodec)
            return avCodec->id;
    }
    return AV_CODEC_ID_NONE;
}

QSize downscaleByHeight(const QSize& source, int newHeight)
{
    float ar = source.width() / (float)source.height();
    return QSize(newHeight * ar, newHeight);
}

QSize downscaleByWidth(const QSize& source, int newWidth)
{
    float ar = source.width() / (float)source.height();
    return QSize(newWidth, newWidth / ar);
}

QSize cropResolution(const QSize& source, const QSize& max)
{
    QSize result = source;
    if (result.height() > max.height())
        result = downscaleByHeight(result, max.height());

    if (result.width() > max.width())
        result = downscaleByWidth(result, max.width());

    return result;
}

QSize maxResolution(AVCodecID codec)
{
    using namespace nx::media;
    struct CodecMaxSize
    {
        AVCodecID codec;
        QSize maxSize;
    };
    static const CodecMaxSize maxSizes[] =
    {
        { AV_CODEC_ID_H263P, QSize(h263::kMaxWidth, h263::kMaxHeight)},
        { AV_CODEC_ID_MPEG2VIDEO, QSize(4092, 4092) }, // Temporary limit mpeg2video to simplify code, will fix it in 4.2.
        { AV_CODEC_ID_MJPEG, QSize(2032, 2032)},
    };

    for(auto& size: maxSizes)
    {
        if (size.codec == codec)
            return size.maxSize;
    }
    return QSize(8192 - 16, 8192 - 16);
}

QSize adjustCodecRestrictions(AVCodecID codec, const QSize& source)
{
    QSize result(source);
    QSize maxSize = maxResolution(codec);
    if (source.width() > maxSize.width() || source.height() > maxSize.height())
    {
        result = cropResolution(result, maxSize);
        result.setWidth(qPower2Round(result.width(), kWidthAlign));
        result.setHeight(qPower2Round(result.height(), kHeightAlign));
        NX_DEBUG(NX_SCOPE_TAG, "Codec '%1' does not support resolution %2, downscale to %3",
            avcodec_get_name(codec), source, result);
    }
    switch (codec)
    {
        case AV_CODEC_ID_MPEG2VIDEO:
            // Width or Height are not allowed to be multiples of 4096 (see ffmpeg sources)
            if ((result.width() & 0xFFF) == 0)
                result.setWidth(result.width() - 4);

            if ((result.height() & 0xFFF) == 0)
                result.setHeight(result.height() - 4);

            if (source != result)
            {
                NX_DEBUG(NX_SCOPE_TAG, "mpeg2video does not support resolution %1, change it to %2",
                    source, result);
            }
            return result;

        default:
            return result;
    }
}

QSize normalizeResolution(const QSize& target, const QSize& source)
{
    if (target.width() == 0 && target.height() > 0)
    {
        if (source.isEmpty())
            return QSize();

        QSize result = downscaleByHeight(source, target.height());
        return result;
    }
    return target;
}

} // namespace nx::transcoding

int suggestBitrate(
    AVCodecID /*codec*/,
    QSize resolution,
    Qn::StreamQuality quality,
    const char* codecName)
{
    // I assume for a Qn::StreamQuality::highest quality 30 fps for 1080 we need 10 mbps
    // I assume for a Qn::StreamQuality::lowest quality 30 fps for 1080 we need 1 mbps

    if (resolution.width() == 0)
        resolution.setWidth(resolution.height() * 4 / 3);

    int hiEnd;
    switch (quality)
    {
        case Qn::StreamQuality::lowest:
            hiEnd = 1024;
            break;
        case Qn::StreamQuality::low:
            hiEnd = 1024 + 512;
            break;
        case Qn::StreamQuality::normal:
            hiEnd = 1024 * 2;
            break;
        case Qn::StreamQuality::high:
            hiEnd = 1024 * 3;
            break;
        case Qn::StreamQuality::rapidReview:
            hiEnd = 1024 * 10;
            break;
        case Qn::StreamQuality::highest:
        default:
            hiEnd = 1024 * 5;
            break;
    }

    float resolutionFactor = resolution.width()*resolution.height() / 1920.0 / 1080;
    resolutionFactor = pow(resolutionFactor, (float)0.63); // 256kbps for 320x240 for Mq quality

    float codecFactor = 1;
    if (codecName)
    {
        // Increase bitrate due to bad quality of libopenh264 coding.
        if (strcmp(codecName, "mpeg4") == 0)
            codecFactor = 1.2f;
        else if (strcmp(codecName, "libopenh264") == 0)
            codecFactor = 4.0f;
    }

    int result = hiEnd * resolutionFactor * codecFactor;
    return qMax(128, result) * 1024;
}

QnCodecParams::Value suggestMediaStreamParams(
    AVCodecID codec,
    Qn::StreamQuality quality)
{
    QnCodecParams::Value params;

    switch (codec)
    {
        case AV_CODEC_ID_MJPEG:
        {
            int qVal = 1;
            switch( quality )
            {
                case Qn::StreamQuality::lowest:
                    qVal = 8;
                    break;
                case Qn::StreamQuality::low:
                    qVal = 4;
                    break;
                case Qn::StreamQuality::normal:
                    qVal = 3;
                    break;
                case Qn::StreamQuality::high:
                    qVal = 2;
                    break;
                case Qn::StreamQuality::highest:
                case Qn::StreamQuality::rapidReview:
                    qVal = 1;
                    break;
                default:
                    break;
            }

            params.insert( QnCodecParams::qmin, qVal );
            params.insert( QnCodecParams::qmax, 20);
        }
        break;
        case AV_CODEC_ID_VP8:
        {
            int cpuUsed = 0;
            int staticThreshold = 0;

            switch (quality)
            {
                case Qn::StreamQuality::lowest:
                    cpuUsed = 5;
                    break;
                case Qn::StreamQuality::low:
                    cpuUsed = 4;
                    break;
                case Qn::StreamQuality::normal:
                    cpuUsed = 3;
                    break;
                case Qn::StreamQuality::high:
                    cpuUsed = 1;
                    break;
                case Qn::StreamQuality::highest:
                case Qn::StreamQuality::rapidReview:
                    cpuUsed = 0;
                    break;
                default:
                    break;
            }

            if (quality <= Qn::StreamQuality::normal)
            {
                // [0..3] Bigger numbers mean less possibilities for encoder.
                params.insert("profile", 1);
                staticThreshold = 1000;
            }

            // Options are taken from https://www.webmproject.org/docs/encoder-parameters/

            params.insert("good", QString());
            params.insert("cpu-used", cpuUsed);
            params.insert("kf-min-dist", 0);
            params.insert("kf-max-dist", 360);
            params.insert("token-parts", 2);
            params.insert("static-thresh", staticThreshold);
            params.insert("min-q", 0);
            params.insert("max-q", 63);
            break;
        }
        default:
            break;
    }

    return params;
}
