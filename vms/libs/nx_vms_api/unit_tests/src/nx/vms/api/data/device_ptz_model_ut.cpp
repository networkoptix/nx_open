// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include <nx/fusion/model_functions.h>
#include <nx/reflect/json.h>
#include <nx/utils/log/to_string.h>
#include <nx/vms/api/data/device_model.h>
#include <nx/vms/api/data/device_ptz_model.h>
#include <nx/vms/api/data/resource_property_key.h>

namespace nx::vms::api::test {

namespace {

constexpr PtzApiTypes kApiTypes[]{
    PtzApiType::operational,
    PtzApiType::configurational,
    (PtzApiType::operational | PtzApiType::configurational),
};

} // namespace

TEST(DevicePtzModel, ApiTypesKeepWireValues)
{
    EXPECT_EQ(std::to_underlying(PtzApiType::operational), 1);
    EXPECT_EQ(std::to_underlying(PtzApiType::configurational), 2);
    EXPECT_EQ(static_cast<int>(PtzApiType::operational | PtzApiType::configurational), 3);

    EXPECT_EQ(nx::toString(PtzApiType::operational), "operational");
    EXPECT_EQ(nx::toString(PtzApiType::configurational), "configurational");
    EXPECT_EQ(nx::toString(PtzApiType::operational | PtzApiType::configurational),
        "operational|configurational");

    for (const auto type: kApiTypes)
    {
        const auto name = nx::toString(type).toStdString();
        SCOPED_TRACE(name);
        const auto quotedName = '"' + name + '"';
        EXPECT_EQ(nx::reflect::json::serialize(type), quotedName);
        EXPECT_EQ(QJson::serialized(type).toStdString(), quotedName);
    }
}

TEST(DevicePtzModel, ApiTypesDeserializeExistingValues)
{
    for (const auto type: kApiTypes)
    {
        const auto name = nx::toString(type).toStdString();
        const auto number = std::to_string(static_cast<int>(type));
        for (const auto& input: {'"' + name + '"', '"' + number + '"'})
        {
            SCOPED_TRACE(input);
            PtzApiTypes parsed;
            ASSERT_TRUE(nx::reflect::json::deserialize(input, &parsed));
            EXPECT_EQ(parsed, type);
            ASSERT_TRUE(QJson::deserialize(QByteArray::fromStdString(input), &parsed));
            EXPECT_EQ(parsed, type);
        }
    }
}

TEST(DevicePtzModel, ControlFlagsAcceptBothOrders)
{
    const auto both = PtzApiType::operational | PtzApiType::configurational;
    for (const auto text: {"operational|configurational", "configurational|operational"})
    {
        PtzApiTypes parsed;
        ASSERT_TRUE(nx::reflect::fromString(text, &parsed));
        EXPECT_EQ(parsed, both);
    }
}

TEST(DevicePtzModel, ControlFlagsUseOneString)
{
    const std::pair<PtzApiTypes, std::string> cases[]{
        {{}, ""},
        {PtzApiType::operational, "operational"},
        {PtzApiType::configurational, "configurational"},
        {(PtzApiType::operational | PtzApiType::configurational), "operational|configurational"},
    };
    for (const auto& [types, name]: cases)
    {
        SCOPED_TRACE(name);
        const auto json = '"' + name + '"';
        EXPECT_EQ(nx::reflect::json::serialize(types), json);
        EXPECT_EQ(QJson::serialized(types).toStdString(), json);
        PtzApiTypes parsed;
        ASSERT_TRUE(nx::reflect::json::deserialize(json, &parsed));
        EXPECT_EQ(parsed, types);
        ASSERT_TRUE(QJson::deserialize(QByteArray::fromStdString(json), &parsed));
        EXPECT_EQ(parsed, types);
    }
}

TEST(DevicePtzModel, MissingOrEmptyControlReportsNoModes)
{
    CameraData camera;
    camera.id = nx::Uuid::createUuid();
    for (const bool addEmptyProperty: {false, true})
    {
        SCOPED_TRACE(addEmptyProperty);
        DeviceModelV4::DbListTypes data;
        std::get<CameraDataList>(data).push_back(camera);
        auto& parameters = std::get<ResourceParamWithRefDataList>(data);
        parameters.emplace_back(camera.id, device_properties::kPtzCapabilities, "1");
        parameters.emplace_back(
            camera.id, device_properties::kConfigurationalPtzCapabilities, "2");
        if (addEmptyProperty)
            parameters.emplace_back(camera.id, device_properties::kPtzControlTypes, "");

        const auto models = DeviceModelV4::fromDbTypes(std::move(data));
        ASSERT_EQ(models.size(), 1);
        ASSERT_TRUE(models.front().ptz);
        EXPECT_EQ(models.front().ptz->availableApis, std::nullopt);
        EXPECT_FALSE(models.front().parameters.contains(device_properties::kPtzControlTypes));
    }
}

TEST(DevicePtzModel, PublishedControlUsesFlagNames)
{
    CameraData camera;
    camera.id = nx::Uuid::createUuid();
    const std::pair<QString, std::optional<PtzApiTypes>> cases[]{
        {"0", std::nullopt},
        {"4", std::nullopt},
        {"any", std::nullopt},
        {"operational|invalid", std::nullopt},
        {"operational", PtzApiType::operational},
        {"configurational", PtzApiType::configurational},
        {"operational|configurational", PtzApiType::operational | PtzApiType::configurational},
    };
    for (const auto& [published, expected]: cases)
    {
        SCOPED_TRACE(published.toStdString());
        DeviceModelV4::DbListTypes data;
        std::get<CameraDataList>(data).push_back(camera);
        auto& parameters = std::get<ResourceParamWithRefDataList>(data);
        parameters.emplace_back(camera.id, device_properties::kPtzCapabilities, "1");
        parameters.emplace_back(
            camera.id, device_properties::kConfigurationalPtzCapabilities, "2");
        parameters.emplace_back(camera.id, device_properties::kPtzControlTypes, published);
        const auto models = DeviceModelV4::fromDbTypes(std::move(data));
        ASSERT_EQ(models.size(), 1);
        ASSERT_TRUE(models.front().ptz);
        EXPECT_EQ(models.front().ptz->availableApis, expected);
        EXPECT_FALSE(models.front().parameters.contains(device_properties::kPtzControlTypes));
    }
}

TEST(DevicePtzModel, AvailableApisIsNotWrittenBackToProperties)
{
    DeviceModelV4 model;
    model.id = nx::Uuid::createUuid();
    model.ptz.emplace().availableApis = (PtzApiType::operational | PtzApiType::configurational);
    const auto data = std::move(model).toDbTypes();
    const auto& parameters = std::get<ResourceParamWithRefDataList>(data);
    EXPECT_EQ(
        std::count_if(parameters.begin(),
            parameters.end(),
            [](const auto& parameter)
            { return parameter.name == device_properties::kPtzControlTypes; }),
        0);
}

template<typename T>
class DevicePtzModelDefaults: public ::testing::Test
{
};

using PtzRequestModels = ::testing::
    Types<PtzPositionFilter, PtzPosition, PtzMovement, PtzViewportMove, PtzAuxiliaryCommand>;
TYPED_TEST_SUITE(DevicePtzModelDefaults, PtzRequestModels);

TYPED_TEST(DevicePtzModelDefaults, CombinedApiInputs)
{
    for (const auto input: {"operational|configurational", "3"})
    {
        SCOPED_TRACE(input);
        const auto json = std::string(R"({"api":")") + input + R"("})";
        TypeParam data;
        ASSERT_TRUE(nx::reflect::json::deserialize(json, &data));
        EXPECT_EQ(data.api, PtzApiType::operational | PtzApiType::configurational);
        ASSERT_TRUE(QJson::deserialize(QByteArray::fromStdString(json), &data));
        EXPECT_EQ(data.api, PtzApiType::operational | PtzApiType::configurational);
    }
}

TYPED_TEST(DevicePtzModelDefaults, OmittedApiUsesOperational)
{
    TypeParam data;
    EXPECT_EQ(data.api, PtzApiType::operational);
    ASSERT_TRUE(nx::reflect::json::deserialize("{}", &data));
    EXPECT_EQ(data.api, PtzApiType::operational);
    ASSERT_TRUE(QJson::deserialize(QByteArray("{}"), &data));
    EXPECT_EQ(data.api, PtzApiType::operational);
}

} // namespace nx::vms::api::test
