// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/utils/uuid.h>

TEST(Uuid, valid_uuid_string)
{
    ASSERT_TRUE(nx::Uuid::isValidUuidString(std::string("fc049201-c4ec-4ea7-81da-2afcc8fbfd3a")));
}

TEST(Uuid, invalid_uuid_string)
{
    ASSERT_FALSE(nx::Uuid::isValidUuidString(std::string("fc049201-c4ec-4ea7-81da-2afcc8fbfd3a@nxtest.com")));
}

namespace {

constexpr std::string_view kUuidStrings[] = {
    "",
    "fc049201-c4ec-4ea7-81da-2afcc8fbfd3a",
    "{fc049201-c4ec-4ea7-81da-2afcc8fbfd3a}",
    "FC049201-C4EC-4EA7-81DA-2AFCC8FBFD3A",
    "00000000-0000-0000-0000-000000000000",
    "0190a5e0-0000-7000-8000-000000000001",
};

constexpr std::string_view kNonUuidStrings[] = {
    "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx",
    "fc049201-c4ec-4ea7-81da-2afcc8fbfd3a@nxtest.com",
    "fc049201-c4ec-4ea7-81da-2afcc8fbfd3aXY",
    "{fc049201-c4ec-4ea7-81da-2afcc8fbfd3aX",
    "{fc049201-c4ec-4ea7-81da-2afcc8fbfd3a",
    "fc049201-c4ec-4ea7-81da-2afcc8fbfd3a}",
    "fc049201c4ec4ea781da2afcc8fbfd3a",
    "fc049201_c4ec_4ea7_81da_2afcc8fbfd3a",
    " fc049201-c4ec-4ea7-81da-2afcc8fbfd3a",
    "fc049201-c4ec-4ea7-81da-2afcc8fbfd3",
};

} // namespace

TEST(Uuid, isUuidString)
{
    for (const auto value: kUuidStrings)
    {
        EXPECT_TRUE(nx::Uuid::isUuidString(value)) << value;
        EXPECT_TRUE(nx::Uuid::isUuidString(QString::fromLatin1(value))) << value;
    }

    for (const auto value: kNonUuidStrings)
    {
        EXPECT_FALSE(nx::Uuid::isUuidString(value)) << value;
        EXPECT_FALSE(nx::Uuid::isUuidString(QString::fromLatin1(value))) << value;
    }
}

TEST(Uuid, parse)
{
    for (const auto value: kUuidStrings)
    {
        const auto id = nx::Uuid::parse(value);
        ASSERT_TRUE(id) << value;
        EXPECT_EQ(*id, nx::Uuid::fromStringSafe(value)) << value;
        EXPECT_EQ(nx::Uuid::parse(QString::fromLatin1(value)), id) << value;
    }

    for (const auto value: kNonUuidStrings)
    {
        EXPECT_EQ(nx::Uuid::parse(value), std::nullopt) << value;
        EXPECT_EQ(nx::Uuid::parse(QString::fromLatin1(value)), std::nullopt) << value;
    }

    const auto empty = nx::Uuid::parse(std::string_view());
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->isNull());
}

TEST(Uuid, uuidV7WithCustomTime)
{
    using namespace std::chrono;
    const auto expectedTime =
        duration_cast<milliseconds>(system_clock().now().time_since_epoch());
    const auto uuid = nx::Uuid::createUuidV7(expectedTime);
    ASSERT_TRUE(uuid.timeSinceEpoch());
    ASSERT_EQ(uuid.timeSinceEpoch(), expectedTime);
    const auto data = uuid.toRfc4122();
    const auto shift = [](uint8_t data, int bits) { return uint64_t(data) << bits; };
    uint64_t rawTimeMs = 0;
    for (int i = 0; i < 6; ++i)
        rawTimeMs |= shift(data[i] , (40 - i * 8));
    EXPECT_EQ(rawTimeMs, (uint64_t) expectedTime.count());
    const QUuid qtUuid = uuid.getQUuid();
    EXPECT_EQ(qtUuid.variant(), QUuid::Variant::DCE);
    EXPECT_EQ(qtUuid.version(), QUuid::Version::UnixEpoch);
    // Check that it is used properly with all those endians.
    const auto copyUuid = nx::Uuid::fromRfc4122(uuid.toRfc4122());
    ASSERT_EQ(copyUuid, uuid);
    ASSERT_TRUE(copyUuid.timeSinceEpoch());
    ASSERT_EQ(copyUuid.timeSinceEpoch(), expectedTime);
}
