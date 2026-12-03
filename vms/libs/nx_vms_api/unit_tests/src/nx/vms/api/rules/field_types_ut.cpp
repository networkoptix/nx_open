// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/fusion/model_functions.h>
#include <nx/reflect/json.h>
#include <nx/utils/json/json.h>
#include <nx/utils/json/qt_containers_reflect.h>
#include <nx/vms/api/rules/field_types.h>

namespace nx::vms::api::rules::test {

namespace {

// QSet iterates these ids in the hash seed order, which is sorted only once in 120 runs.
const UuidSelection kSelection{
    .ids =
        {
            nx::Uuid("00000000-0000-0000-0000-000000000005"),
            nx::Uuid("00000000-0000-0000-0000-000000000003"),
            nx::Uuid("00000000-0000-0000-0000-000000000001"),
            nx::Uuid("00000000-0000-0000-0000-000000000004"),
            nx::Uuid("00000000-0000-0000-0000-000000000002"),
        },
    .all = true,
};

} // namespace

TEST(UuidSelection, FusionSerializesSortedIds)
{
    const auto json = QJson::serialized(kSelection);
    EXPECT_EQ(json.toStdString(),
        R"({"all":true,"ids":[)"
        R"("{00000000-0000-0000-0000-000000000001}",)"
        R"("{00000000-0000-0000-0000-000000000002}",)"
        R"("{00000000-0000-0000-0000-000000000003}",)"
        R"("{00000000-0000-0000-0000-000000000004}",)"
        R"("{00000000-0000-0000-0000-000000000005}"]})");

    UuidSelection deserialized;
    ASSERT_TRUE(QJson::deserialize(json, &deserialized));
    EXPECT_EQ(kSelection, deserialized);
}

TEST(UuidSelection, ReflectSerializesSortedIds)
{
    const auto json = nx::reflect::json::serialize(kSelection);
    EXPECT_EQ(json,
        R"({"ids":[)"
        R"("{00000000-0000-0000-0000-000000000001}",)"
        R"("{00000000-0000-0000-0000-000000000002}",)"
        R"("{00000000-0000-0000-0000-000000000003}",)"
        R"("{00000000-0000-0000-0000-000000000004}",)"
        R"("{00000000-0000-0000-0000-000000000005}"],"all":true})");

    const auto [deserialized, result] = nx::reflect::json::deserialize<UuidSelection>(json);
    ASSERT_TRUE(result.success) << result.errorDescription;
    EXPECT_EQ(kSelection, deserialized);
}

// The REST API serializes v4+ responses with the nx::json contexts.
TEST(UuidSelection, NxJsonSerializesSortedIds)
{
    for (const bool stripDefault: {false, true})
    {
        SCOPED_TRACE(stripDefault ? "stripDefault" : "full");
        EXPECT_EQ(nx::reflect::json::serialize(nx::json::serialized(kSelection, stripDefault)),
            R"({"ids":[)"
            R"("00000000-0000-0000-0000-000000000001",)"
            R"("00000000-0000-0000-0000-000000000002",)"
            R"("00000000-0000-0000-0000-000000000003",)"
            R"("00000000-0000-0000-0000-000000000004",)"
            R"("00000000-0000-0000-0000-000000000005"],"all":true})");
    }
}

} // namespace nx::vms::api::rules::test
