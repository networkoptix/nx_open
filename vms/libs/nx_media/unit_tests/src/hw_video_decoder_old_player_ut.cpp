// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <cerrno>
#include <memory>

#include <gtest/gtest.h>

#include <QtGui/rhi/qrhi.h>

#include <nx/media/ffmpeg/frame_info.h>
#include <nx/media/ffmpeg/hw_video_decoder_old_player.h>
#include <nx/media/rhi_reference.h>

extern "C" {
#include <libavutil/error.h>
} // extern "C"

namespace nx::media::test {

TEST(HwVideoDecoderOldPlayer, failsWithNegativeResultAfterRhiDestruction)
{
    QRhiNullInitParams params;
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::Null, &params));
    ASSERT_TRUE(rhi);

    HwVideoDecoderOldPlayer decoder(RhiReference::get(rhi.get()));
    CLVideoDecoderOutputPtr frame(new CLVideoDecoderOutput());

    // There is nothing to flush, which is not an error.
    EXPECT_FALSE(decoder.decode(/*data*/ nullptr, &frame));
    EXPECT_EQ(0, decoder.getLastDecodeResult());

    rhi.reset();

    // The negative result makes the owner recreate the decoder.
    EXPECT_FALSE(decoder.decode(/*data*/ nullptr, &frame));
    EXPECT_EQ(AVERROR(ENODEV), decoder.getLastDecodeResult());
}

} // namespace nx::media::test
