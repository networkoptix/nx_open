// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <decoders/audio/ffmpeg_audio_decoder.h>
#include <nx/media/audio/format.h>
#include <nx/media/audio_data_packet.h>
#include <nx/media/config.h>

// The client plays the decoded data in the format of the codec parameters, so the decoder has to
// give that very format.
TEST(QnFfmpegAudioDecoder, opusOutputMatchesCodecParameters)
{
    constexpr int kSampleRate = 48000;
    constexpr int kSamplesPerPacket = 960; //< 20 ms.
    constexpr uint8_t kSilence[] = {0xF8, 0xFF, 0xFE}; //< A 20 ms mono packet.

    // As nx::rtp::OpusParser makes them.
    auto parameters = std::make_shared<CodecParameters>();
    auto* av = parameters->getAvCodecParameters();
    av->codec_type = AVMEDIA_TYPE_AUDIO;
    av->codec_id = AV_CODEC_ID_OPUS;
    av->sample_rate = kSampleRate;
    av->format = AV_SAMPLE_FMT_FLTP;
    av_channel_layout_default(&av->ch_layout, 1);

    QnWritableCompressedAudioDataPtr packet(new QnWritableCompressedAudioData(sizeof(kSilence)));
    packet->compressionType = AV_CODEC_ID_OPUS;
    packet->context = parameters;
    packet->m_data.write((const char*) kSilence, sizeof(kSilence));

    QnCompressedAudioDataPtr data = packet;
    QnFfmpegAudioDecoder decoder(data);
    ASSERT_TRUE(decoder.isInitialized());

    nx::utils::ByteArray result(
        /*capacity*/ 192000, CL_MEDIA_ALIGNMENT, AV_INPUT_BUFFER_PADDING_SIZE);
    ASSERT_TRUE(decoder.decode(data, result));

    const auto format = nx::media::audio::formatFromMediaContext(parameters);
    ASSERT_EQ(
        (int) result.size(), kSamplesPerPacket * format.channelCount * format.sampleSize / 8);
}
