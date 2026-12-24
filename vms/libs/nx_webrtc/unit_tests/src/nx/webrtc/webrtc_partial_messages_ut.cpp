// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/webrtc/webrtc_partial_messages.h>

namespace nx::webrtc::test {

using Kind = PartialMessages::Kind;

static constexpr size_t kMaxSize = 10;
static constexpr int kStream = 1;
static constexpr int kOtherStream = 3;

TEST(WebRtcPartialMessages, WholeMessageIsTakenAtOnce)
{
    PartialMessages messages(kMaxSize);
    EXPECT_EQ(messages.add(Kind::string, kStream, "hello", /*last*/ true), "hello");
    EXPECT_EQ(messages.size(), 0);
}

TEST(WebRtcPartialMessages, PartsAreJoined)
{
    PartialMessages messages(kMaxSize);
    EXPECT_EQ(messages.add(Kind::string, kStream, "ab", /*last*/ false), std::nullopt);
    EXPECT_EQ(messages.add(Kind::string, kStream, "cd", /*last*/ false), std::nullopt);
    EXPECT_EQ(messages.size(), 4);
    EXPECT_EQ(messages.add(Kind::string, kStream, "ef", /*last*/ true), "abcdef");
    EXPECT_EQ(messages.size(), 0);
}

TEST(WebRtcPartialMessages, StreamsAndKindsAreKeptApart)
{
    PartialMessages messages(kMaxSize);
    messages.add(Kind::string, kStream, "a", /*last*/ false);
    messages.add(Kind::string, kOtherStream, "x", /*last*/ false);
    messages.add(Kind::binary, kStream, "1", /*last*/ false);

    EXPECT_EQ(messages.add(Kind::string, kOtherStream, "y", /*last*/ true), "xy");
    EXPECT_EQ(messages.add(Kind::binary, kStream, "2", /*last*/ true), "12");
    EXPECT_EQ(messages.add(Kind::string, kStream, "b", /*last*/ true), "ab");
    EXPECT_EQ(messages.size(), 0);
}

TEST(WebRtcPartialMessages, MessageOfTheMaxSizeIsTaken)
{
    PartialMessages messages(kMaxSize);
    messages.add(Kind::string, kStream, "01234", /*last*/ false);
    EXPECT_EQ(messages.add(Kind::string, kStream, "56789", /*last*/ true), "0123456789");
}

TEST(WebRtcPartialMessages, MessageOverTheMaxSizeIsDroppedUpToItsLastPart)
{
    PartialMessages messages(kMaxSize);
    messages.add(Kind::string, kStream, "01234", /*last*/ false);
    EXPECT_EQ(messages.add(Kind::string, kStream, "56789", /*last*/ false), std::nullopt);
    EXPECT_EQ(messages.add(Kind::string, kStream, "a", /*last*/ false), std::nullopt);
    EXPECT_EQ(messages.size(), 0);
    EXPECT_EQ(messages.add(Kind::string, kStream, "b", /*last*/ true), std::nullopt);

    EXPECT_EQ(messages.add(Kind::string, kStream, "next", /*last*/ true), "next");
}

TEST(WebRtcPartialMessages, LastPartOverTheMaxSizeDropsTheMessage)
{
    PartialMessages messages(kMaxSize);
    messages.add(Kind::string, kStream, "01234", /*last*/ false);
    EXPECT_EQ(messages.add(Kind::string, kStream, "567890", /*last*/ true), std::nullopt);
    EXPECT_EQ(messages.size(), 0);

    EXPECT_EQ(messages.add(Kind::string, kStream, "next", /*last*/ true), "next");
}

TEST(WebRtcPartialMessages, DroppedPartDropsItsMessage)
{
    PartialMessages messages(kMaxSize);

    // A middle part: the rest of the message is not joined with a hole in it.
    messages.add(Kind::binary, kStream, "ab", /*last*/ false);
    messages.drop(Kind::binary, kStream, /*last*/ false);
    EXPECT_EQ(messages.add(Kind::binary, kStream, "cd", /*last*/ false), std::nullopt);
    EXPECT_EQ(messages.add(Kind::binary, kStream, "ef", /*last*/ true), std::nullopt);
    EXPECT_EQ(messages.add(Kind::binary, kStream, "next", /*last*/ true), "next");

    // The last part: what came before it is not joined with the next message.
    messages.add(Kind::binary, kStream, "ab", /*last*/ false);
    messages.drop(Kind::binary, kStream, /*last*/ true);
    EXPECT_EQ(messages.size(), 0);
    EXPECT_EQ(messages.add(Kind::binary, kStream, "next", /*last*/ true), "next");
}

TEST(WebRtcPartialMessages, PartsOfAllTheMessagesAreBounded)
{
    PartialMessages messages(kMaxSize);
    messages.add(Kind::string, kStream, "012345", /*last*/ false);

    // Would make the parts kept outgrow the max size, though the message itself does not.
    EXPECT_EQ(messages.add(Kind::string, kOtherStream, "abcde", /*last*/ false), std::nullopt);
    EXPECT_EQ(messages.size(), 6);
    EXPECT_EQ(messages.add(Kind::string, kOtherStream, "f", /*last*/ true), std::nullopt);

    // A whole message is not kept, so it is not bounded by the parts of others.
    EXPECT_EQ(messages.add(Kind::string, kOtherStream, "abcdefgh", /*last*/ true), "abcdefgh");
    EXPECT_EQ(messages.add(Kind::string, kStream, "6789", /*last*/ true), "0123456789");
}

TEST(WebRtcPartialMessages, EmptyMessageForgetsTheOneBeingReceived)
{
    PartialMessages messages(kMaxSize);
    messages.add(Kind::string, kStream, "ab", /*last*/ false);
    messages.add(Kind::binary, kStream, "12", /*last*/ false);

    messages.erase(Kind::string, kStream);
    EXPECT_EQ(messages.size(), 2);
    EXPECT_EQ(messages.add(Kind::string, kStream, "cd", /*last*/ true), "cd");
    EXPECT_EQ(messages.add(Kind::binary, kStream, "34", /*last*/ true), "1234");
}

// Stream ids are reused by the channels opened later.
TEST(WebRtcPartialMessages, ClosedStreamLeavesNothingBehind)
{
    PartialMessages messages(kMaxSize);
    messages.add(Kind::string, kStream, "0123", /*last*/ false);
    messages.add(Kind::binary, kStream, "4567", /*last*/ false);
    messages.add(Kind::string, kOtherStream, "ab", /*last*/ false);

    messages.eraseStream(kStream);
    EXPECT_EQ(messages.size(), 2);
    EXPECT_EQ(messages.add(Kind::string, kStream, "next", /*last*/ true), "next");
    EXPECT_EQ(messages.add(Kind::string, kOtherStream, "cdefgh", /*last*/ false), std::nullopt);
    EXPECT_EQ(messages.add(Kind::string, kOtherStream, "ij", /*last*/ true), "abcdefghij");
}

} // namespace nx::webrtc::test
