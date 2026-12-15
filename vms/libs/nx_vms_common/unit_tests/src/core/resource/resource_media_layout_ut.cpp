// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <core/resource/resource_media_layout.h>

namespace nx::vms::common::test {

TEST(QnCustomResourceVideoLayout, fromString)
{
    const auto layout = [](const QString& value)
    {
        const auto result = QnCustomResourceVideoLayout::fromString(value);
        return QString("%1x%2:%3")
            .arg(result->size().width())
            .arg(result->size().height())
            .arg(result->channelCount());
    };

    ASSERT_EQ("4x1:4", layout("width=4;height=1;sensors=3,2,1,0"));
    ASSERT_EQ("3x2:4", layout("width=3;height=2;sensors=0,1,2,-1,3,-1"));
    ASSERT_EQ("8x1:8", layout("width=8"));

    ASSERT_EQ("1x1:1", layout("width=2000000000"));
    ASSERT_EQ("1x1:1", layout("width=65536;height=65536"));
    ASSERT_EQ("1x1:1", layout("width=-5"));
    ASSERT_EQ("1x1:1", layout("height=0"));
    ASSERT_EQ("1x1:1", layout("width=9"));
    ASSERT_EQ("1x1:1", layout("width=3;height=3"));
}

} // namespace nx::vms::common::test
