// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/media/video_data_packet.h>
#include <nx/webrtc/webrtc_reader.h>
#include <nx/webrtc/webrtc_receiver.h>

namespace nx::webrtc::test {

using namespace std::chrono;

static QnAbstractMediaDataPtr frame(qint64 timestampUs, bool isKeyFrame = false)
{
    auto result = std::make_shared<QnWritableCompressedVideoData>();
    result->timestamp = timestampUs;
    if (isKeyFrame)
        result->flags |= QnAbstractMediaData::MediaFlags_AVKey;
    return result;
}

static std::optional<qint64> nextTimestamp(Reader* reader)
{
    if (const auto media = reader->next(milliseconds::zero()))
        return media->timestamp;
    return std::nullopt;
}

class WebRtcReader: public ::testing::Test
{
protected:
    virtual void TearDown() override { receiver.stop(); }

    const std::shared_ptr<Reader> reader = std::make_shared<Reader>(/*maxSize*/ 3);
    // Not started by an Ice, so it needs no Session.
    Receiver receiver{/*session*/ nullptr, reader};
};

TEST_F(WebRtcReader, ReadingStartsWithAKeyframe)
{
    reader->attach(&receiver);
    EXPECT_TRUE(reader->pushFrame(frame(1, /*isKeyFrame*/ true))); //< Not opened: nobody reads.
    reader->open();
    EXPECT_FALSE(reader->pushFrame(frame(2))); //< Dropped: the publisher is to be asked.
    EXPECT_TRUE(reader->pushFrame(frame(3, /*isKeyFrame*/ true)));
    EXPECT_TRUE(reader->pushFrame(frame(4)));

    EXPECT_EQ(nextTimestamp(reader.get()), 3);
    EXPECT_EQ(nextTimestamp(reader.get()), 4);
    EXPECT_FALSE(reader->next(milliseconds::zero()));
}

TEST_F(WebRtcReader, ReadingFallenBehindStartsOverWithTheNextKeyframe)
{
    reader->attach(&receiver);
    reader->open();
    reader->pushFrame(frame(1, /*isKeyFrame*/ true));
    reader->pushFrame(frame(2));
    reader->pushFrame(frame(3));
    // Over the max size: the frames before it are dropped, and so is it.
    EXPECT_FALSE(reader->pushFrame(frame(4)));
    EXPECT_TRUE(reader->pushFrame(frame(5, /*isKeyFrame*/ true)));

    EXPECT_EQ(nextTimestamp(reader.get()), 5);
}

TEST_F(WebRtcReader, FramesLeftAreReadAfterThePublisherIsGone)
{
    reader->attach(&receiver);
    reader->open();
    reader->pushFrame(frame(1, /*isKeyFrame*/ true));
    receiver.stop();

    EXPECT_EQ(nextTimestamp(reader.get()), 1);
    EXPECT_FALSE(reader->next(seconds(10))); //< At once, with no publisher.
}

TEST_F(WebRtcReader, CloseWakesTheReadingUp)
{
    reader->attach(&receiver);
    reader->open();
    std::thread closing(
        [this]()
        {
            std::this_thread::sleep_for(milliseconds(50));
            reader->close();
        });
    EXPECT_FALSE(reader->next(seconds(10)));
    closing.join();
}

// The next publish of a Device attaches its Receiver before the previous Session is destroyed.
TEST_F(WebRtcReader, StopOfThePreviousPublishLeavesTheReaderToTheNextOne)
{
    Receiver next(/*session*/ nullptr, reader);
    reader->attach(&receiver);
    reader->open();
    reader->pushFrame(frame(1, /*isKeyFrame*/ true));

    reader->attach(&next);
    receiver.stop();
    EXPECT_TRUE(reader->isStarted());

    // The frames of the next publish do not follow those of the previous one.
    EXPECT_FALSE(reader->pushFrame(frame(2)));
    EXPECT_TRUE(reader->pushFrame(frame(3, /*isKeyFrame*/ true)));
    EXPECT_EQ(nextTimestamp(reader.get()), 3);

    next.stop();
    EXPECT_FALSE(reader->isStarted());
}

} // namespace nx::webrtc::test
