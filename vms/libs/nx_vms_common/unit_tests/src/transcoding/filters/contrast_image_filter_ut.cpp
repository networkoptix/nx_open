// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <array>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include <nx/media/ffmpeg/frame_info.h>
#include <transcoding/filters/contrast_image_filter.h>
#include <transcoding/filters/crop_image_filter.h>

namespace transcoding::filters::test {

// FilterChain enhances a zoom window right after cropping it. The crop references the source
// buffers, so the planes of the result start at the zoom window's left edge, aligned or not, and
// its width need not be a multiple of 16. Every pixel must still be enhanced, the same way.
class ContrastImageFilter: public ::testing::TestWithParam<double>
{
};

TEST_P(ContrastImageFilter, zoomWindowWithUnalignedEdges)
{
    const QSize frameSize(960, 540);
    CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());
    ASSERT_TRUE(frame->reallocate(frameSize, AV_PIX_FMT_YUV420P));
    // Luma 64..191, so the enhancement stretches it and changes almost every value.
    for (int y = 0; y < frame->height; ++y)
    {
        for (int x = 0; x < frame->width; ++x)
            frame->data[0][y * frame->linesize[0] + x] = 64 + (x + y) % 128;
    }
    for (int plane = 1; plane <= 2; ++plane)
    {
        for (int y = 0; y < frame->height / 2; ++y)
            memset(frame->data[plane] + y * frame->linesize[plane], 128, frame->width / 2);
    }

    // 60 px off each side, as in VMS-63914: the crop is 840x420 from x=60.
    QnCropImageFilter crop(QRectF(60.0 / 960, 60.0 / 540, 840.0 / 960, 420.0 / 540));
    const auto cropped = crop.updateImage(frame);
    ASSERT_EQ(QSize(840, 420), cropped->size());

    // Keep the source values: the enhancement works in place on the shared buffers.
    std::vector<uint8_t> source(cropped->width * cropped->height);
    for (int y = 0; y < cropped->height; ++y)
    {
        memcpy(source.data() + y * cropped->width,
            cropped->data[0] + y * cropped->linesize[0],
            cropped->width);
    }

    nx::vms::api::ImageCorrectionData params;
    params.enabled = true;
    params.gamma = GetParam();
    QnContrastImageFilter filter(params);
    const auto result = filter.updateImage(cropped);
    ASSERT_EQ(QSize(840, 420), result->size());

    // The same source value must map to the same enhanced one everywhere in the frame.
    std::array<int, 256> mapping;
    mapping.fill(-1);
    int changed = 0;
    for (int y = 0; y < result->height; ++y)
    {
        for (int x = 0; x < result->width; ++x)
        {
            const uint8_t in = source[y * result->width + x];
            const uint8_t out = result->data[0][y * result->linesize[0] + x];
            if (mapping[in] < 0)
                mapping[in] = out;
            ASSERT_EQ(mapping[in], out) << "x=" << x << " y=" << y << " source=" << int(in);
            if (in != out)
                ++changed;
        }
    }
    ASSERT_GT(changed, result->width * result->height / 2);
}

// Gamma 1 is the default, 0 is auto gamma, which goes through the gamma table.
INSTANTIATE_TEST_SUITE_P(Gamma, ContrastImageFilter, ::testing::Values(1.0, 0.0));

} // namespace transcoding::filters::test
