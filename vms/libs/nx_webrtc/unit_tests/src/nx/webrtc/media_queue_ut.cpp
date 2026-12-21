// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/media/audio_data_packet.h>
#include <nx/media/video_data_packet.h>
#include <nx/webrtc/media_queue.h>

QnAbstractMediaDataPtr createVideoPacket(bool keyFrame)
{
    QnAbstractMediaDataPtr data(new QnWritableCompressedVideoData());
    if (keyFrame)
        data->flags |= QnAbstractMediaData::MediaFlags_AVKey;

    return data;
}

QnAbstractMediaDataPtr createAudioPacket()
{
    QnWritableCompressedAudioDataPtr data(new QnWritableCompressedAudioData());
    data->flags |= QnAbstractMediaData::MediaFlags_AVKey;

    return data;
}

TEST(MediaQueue, OverflowDropsTheFirstGopOfOneStream)
{
    nx::vms::server::MediaQueue queue(7);
    nx::Uuid stream1("11111111-1111-1111-1111-111111111111");
    nx::Uuid stream2("22222222-2222-2222-2222-222222222222");

    queue.putData(createVideoPacket(/*keyFrame*/ true), stream1);
    queue.putData(createAudioPacket(), stream1);
    queue.putData(createVideoPacket(/*keyFrame*/ true), stream2);
    queue.putData(createAudioPacket(), stream2);
    queue.putData(createVideoPacket(/*keyFrame*/ false), stream1);
    queue.putData(createVideoPacket(/*keyFrame*/ false), stream2);
    queue.putData(createVideoPacket(/*keyFrame*/ true), stream1);
    queue.putData(createVideoPacket(/*keyFrame*/ false), stream1);

    // The first GOP of the first stream goes, with all its audio inside it, and the data of the
    // second stream stays as it is.
    auto entry = queue.popEntry(false);
    ASSERT_EQ(entry.key, stream2);
    ASSERT_TRUE(entry.media->isKeyFrame());

    entry = queue.popEntry(false);
    ASSERT_EQ(entry.key, stream2);
    ASSERT_EQ(entry.media->dataType, QnAbstractMediaData::AUDIO);

    entry = queue.popEntry(false);
    ASSERT_EQ(entry.key, stream2);
    ASSERT_FALSE(entry.media->isKeyFrame());
}
