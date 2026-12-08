// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/media/ffmpeg/frame_info.h>
#include <transcoding/filters/crop_image_filter.h>

namespace transcoding::filters::test {

TEST(CropImageFilter, resultHasRectSize)
{
    CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());
    ASSERT_TRUE(frame->reallocate(QSize(1280, 720), AV_PIX_FMT_YUV420P));
    QnCropImageFilter filter(QRect(256, 64, 640, 480), /*alignSize*/ false);
    ASSERT_EQ(QSize(640, 480), filter.updateImage(frame)->size());
}

// A left edge that is not a multiple of 64 must not be moved to keep the planes aligned.
TEST(CropImageFilter, unalignedLeftEdge)
{
    CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());
    ASSERT_TRUE(frame->reallocate(QSize(1920, 1080), AV_PIX_FMT_YUV420P));
    for (int y = 0; y < frame->height; ++y)
    {
        for (int x = 0; x < frame->width; ++x)
            frame->data[0][y * frame->linesize[0] + x] = x >> 3;
    }

    QnCropImageFilter filter(QRect(480, 270, 960, 540), /*alignSize*/ false);
    const auto result = filter.updateImage(frame);
    ASSERT_EQ(QSize(960, 540), result->size());
    ASSERT_EQ(480 >> 3, result->data[0][0]);
}

// The result shares the source buffers and keeps them alive on its own.
TEST(CropImageFilter, resultOutlivesSourceAndFilter)
{
    CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());
    ASSERT_TRUE(frame->reallocate(QSize(1280, 720), AV_PIX_FMT_YUV420P));
    frame->data[0][64 * frame->linesize[0] + 256] = 42;
    const uint8_t* const sourceData = frame->data[0];

    CLVideoDecoderOutputPtr result;
    {
        QnCropImageFilter filter(QRect(256, 64, 640, 480), /*alignSize*/ false);
        result = filter.updateImage(frame);
    }
    ASSERT_EQ(sourceData + 64 * frame->linesize[0] + 256, result->data[0]);
    frame.reset();
    ASSERT_EQ(42, result->data[0][0]);
}

} // namespace transcoding::filters::test
