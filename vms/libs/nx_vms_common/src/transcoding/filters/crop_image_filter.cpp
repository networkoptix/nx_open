// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "crop_image_filter.h"

#include <nx/media/ffmpeg/ffmpeg_utils.h>
#include <nx/media/ffmpeg/frame_info.h>
#include <nx/utils/log/log.h>
#include <transcoding/transcoding_utils.h>

static QRectF cwiseMul(const QRectF &l, const QSizeF &r)
{
    return QRectF(
        l.left()   * r.width(),
        l.top()    * r.height(),
        l.width()  * r.width(),
        l.height() * r.height()
        );
}

QnCropImageFilter::QnCropImageFilter(const QRectF& rect, bool alignSize):
    m_alignSize(alignSize),
    m_rectF(rect)
{
}

QnCropImageFilter::QnCropImageFilter(const QRect& rect, bool alignSize):
    m_alignSize(alignSize),
    m_rect(rect)
{
}

CLVideoDecoderOutputPtr QnCropImageFilter::updateImage(const CLVideoDecoderOutputPtr& frame)
{
    if (m_rect.isEmpty() && m_rectF.isEmpty())
        return frame;

    if (!m_rectF.isNull() && (m_rect.isNull() || frame->size() != m_size))
    {
        m_size = frame->size();
        m_rect = rect(m_size);
        if (m_rect.isEmpty())
            return frame;
    }

    // Shares the source buffers by reference: no copy, and the result outlives this filter.
    CLVideoDecoderOutputPtr result(new CLVideoDecoderOutput());
    if (const auto status = av_frame_ref(result.get(), frame.get()); status < 0)
    {
        NX_WARNING(this,
            "Failed to reference frame, Ffmpeg error %1",
            nx::media::ffmpeg::avErrorToString(status));
        return frame;
    }
    result->assignMiscData(frame.get());
    result->crop_left = m_rect.left();
    result->crop_top = m_rect.top();
    result->crop_right = result->width - m_rect.x() - m_rect.width();
    result->crop_bottom = result->height - m_rect.y() - m_rect.height();
    if (const auto status = av_frame_apply_cropping(result.get(), AV_FRAME_CROP_UNALIGNED);
        status < 0)
    {
        NX_WARNING(this,
            "Failed to crop frame, Ffmpeg error %1",
            nx::media::ffmpeg::avErrorToString(status));
    }
    return result;
}

QSize QnCropImageFilter::updatedResolution(const QSize& srcSize)
{
    const QRect rect = this->rect(srcSize);
    return rect.isEmpty() ? srcSize : rect.size();
}

QRect QnCropImageFilter::rect(const QSize& srcSize) const
{
    if (m_rectF.isNull())
        return m_rect;

    QRect rect(cwiseMul(m_rectF, srcSize).toRect());
    if (rect.isEmpty())
        return {};

    if (m_alignSize)
        rect = nx::transcoding::roundRect(rect);
    return rect.intersected(QRect(QPoint(), srcSize));
}
