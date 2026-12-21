// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <cstring>
#include <vector>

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

// Each colored rectangle of a frame, cropped as a zoom window, comes out whole and nothing else.
TEST(CropImageFilter, zoomWindowCropsExactlyTheRequestedArea)
{
    struct Color
    {
        uint8_t y, u, v;
    };
    struct Area
    {
        QRect rect;
        Color color;
    };
    const QSize frameSize(960, 540);
    const Color background{16, 128, 128};
    // Even edges, left edges and widths off the 16/32 grid.
    const std::vector<Area> areas{
        {{60, 60, 200, 120}, {82, 90, 240}},
        {{300, 90, 150, 250}, {145, 54, 34}},
        {{502, 350, 394, 130}, {41, 240, 110}},
        {{6, 400, 54, 94}, {235, 128, 128}},
    };

    CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());
    ASSERT_TRUE(frame->reallocate(frameSize, AV_PIX_FMT_YUV420P));
    const auto fill = [&](const QRect& rect, Color color)
    {
        for (int y = rect.top(); y <= rect.bottom(); ++y)
            memset(frame->data[0] + y * frame->linesize[0] + rect.left(), color.y, rect.width());
        for (int y = rect.top() / 2; y <= rect.bottom() / 2; ++y)
        {
            memset(frame->data[1] + y * frame->linesize[1] + rect.left() / 2,
                color.u,
                rect.width() / 2);
            memset(frame->data[2] + y * frame->linesize[2] + rect.left() / 2,
                color.v,
                rect.width() / 2);
        }
    };
    fill(QRect(QPoint(), frameSize), background);
    for (const auto& area: areas)
        fill(area.rect, area.color);

    for (const auto& area: areas)
    {
        SCOPED_TRACE(testing::Message()
            << area.rect.x() << "," << area.rect.y() << " " << area.rect.width() << "x"
            << area.rect.height());
        QnCropImageFilter filter(QRectF((double) area.rect.x() / frameSize.width(),
            (double) area.rect.y() / frameSize.height(),
            (double) area.rect.width() / frameSize.width(),
            (double) area.rect.height() / frameSize.height()));
        const auto result = filter.updateImage(frame);
        ASSERT_EQ(area.rect.size(), result->size());

        const auto countMismatches = [&](int plane, int width, int height, uint8_t expected)
        {
            int count = 0;
            for (int y = 0; y < height; ++y)
            {
                const uint8_t* line = result->data[plane] + y * result->linesize[plane];
                count +=
                    std::count_if(line, line + width, [&](uint8_t v) { return v != expected; });
            }
            return count;
        };
        const int w = result->width;
        const int h = result->height;
        ASSERT_EQ(0, countMismatches(0, w, h, area.color.y));
        ASSERT_EQ(0, countMismatches(1, w / 2, h / 2, area.color.u));
        ASSERT_EQ(0, countMismatches(2, w / 2, h / 2, area.color.v));
    }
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
