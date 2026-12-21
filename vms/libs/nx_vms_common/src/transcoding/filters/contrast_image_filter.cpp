// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "contrast_image_filter.h"

#include <nx/media/ffmpeg/frame_info.h>
#include <nx/media/sse_helper.h>
#include <nx/utils/math/math.h>

QnContrastImageFilter::QnContrastImageFilter(const nx::vms::api::ImageCorrectionData& params):
    m_params(params),
    m_lastGamma(-1.0)
{
    memset(m_gammaCorrection, 0, sizeof(m_gammaCorrection));
}

bool QnContrastImageFilter::isFormatSupported(CLVideoDecoderOutput* frame) const
{
    return frame->data[1]; //< if several video planes are present, format is supported
}

CLVideoDecoderOutputPtr QnContrastImageFilter::updateImage(const CLVideoDecoderOutputPtr& srcFrame)
{
    const CLVideoDecoderOutputPtr& frame = srcFrame;

    static const float GAMMA_EPS = 0.01f;

    if (!m_params.enabled)
        return frame;
    if (!isFormatSupported(frame.data()))
        return frame;

    m_gamma.analyseImage(frame->data[0], frame->width, frame->height, frame->linesize[0], m_params);

    if (qAbs(m_gamma.gamma - m_lastGamma) > GAMMA_EPS && m_gamma.gamma != 1.0)
    {
        // update gamma table
        for (int i = 0; i < 256; ++i)
            m_gammaCorrection[i] = quint8(qMin(255.0, pow(i / 255.0f, m_gamma.gamma) * 255.0));
        m_lastGamma = m_gamma.gamma;
    }

    #if defined(NX_SSE2_SUPPORTED)
    const quint16 aCoeff = quint16(m_gamma.aCoeff * 256.0f + 0.5);
    const __m128i aFactor = _mm_set1_epi16(aCoeff);
    const quint8 bCoeff = quint8(qAbs(m_gamma.bCoeff) * 256.0 + 0.5);
    const __m128i bFactor = _mm_set1_epi8(bCoeff);

    // A cropped frame references the source planes, so a line may start at any address and
    // end in the middle of a vector.
    for (int y = 0; y < frame->height; ++y)
    {
        quint8* const line = frame->data[0] + y * frame->linesize[0];
        quint8* const lineEnd = line + frame->width;
        quint8* pixel = line;
        for (; lineEnd - pixel >= 16; pixel += 16)
        {
            const __m128i v = _mm_subs_epu8(_mm_loadu_si128((const __m128i*) pixel), bFactor);
            _mm_storeu_si128((__m128i*) pixel,
                _mm_packus_epi16(
                    _mm_mulhi_epu16(_mm_unpacklo_epi8(_mm_setzero_si128(), v), aFactor),
                    _mm_mulhi_epu16(_mm_unpackhi_epi8(_mm_setzero_si128(), v), aFactor)));
        }
        // The same arithmetic, the signed saturation of _mm_packus_epi16() included.
        for (; pixel < lineEnd; ++pixel)
            *pixel = qBound(0, int(qint16((qMax(*pixel - bCoeff, 0) * aCoeff) >> 8)), 255);

        if (m_gamma.gamma != 1.0)
        {
            for (pixel = line; pixel < lineEnd; ++pixel)
                *pixel = m_gammaCorrection[*pixel];
        }
    }
    #elif defined(__arm__) && defined(__ARM_NEON)
        // TODO: ARM.
    #else
        // TODO: C fallback routine.
    #endif

    return frame;
}
