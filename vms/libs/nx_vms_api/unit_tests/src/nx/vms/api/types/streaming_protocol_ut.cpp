// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/vms/api/types/streaming_protocol.h>

namespace nx::vms::api::streaming_protocol::test {

TEST(StreamingProtocol, isSecureUrl)
{
    EXPECT_FALSE(isSecureUrl(nx::Url("rtsp://host/path")));
    EXPECT_TRUE(isSecureUrl(nx::Url("rtsps://host/path")));
    EXPECT_TRUE(isSecureUrl(nx::Url("https://host/path"))); //< RTSP over HTTPS.
    EXPECT_FALSE(isSecureUrl(nx::Url("http://host/path")));
}

} // namespace nx::vms::api::streaming_protocol::test
