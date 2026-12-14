// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <QtCore/QVariant>

#include <nx/vms/client/core/jsapi/detail/resources_structures.h>
#include <nx/vms/client/core/jsapi/globals.h>
#include <nx/vms/client/core/jsapi/types.h>

namespace nx::vms::client::core::test {

/**
 * The channel to the page passes an object as a map and an array as a list, in both directions.
 */
class JsApiTypesTest: public ::testing::Test
{
protected:
    JsApiTypesTest() { jsapi::registerTypes(); }

    static jsapi::Resource camera(const QString& name)
    {
        jsapi::Resource result;
        result.id.id = nx::Uuid::createUuid();
        result.id.localSystemId = nx::Uuid::createUuid();
        result.name = name;
        result.type = jsapi::ResourceType::camera;
        return result;
    }
};

TEST_F(JsApiTypesTest, resourceIsPassedToPageAsObject)
{
    const auto resource = camera("Entrance");

    const auto object = QVariant::fromValue(resource).value<QVariantMap>();

    EXPECT_EQ(object["id"].toString(), QString(resource.id));
    EXPECT_EQ(object["name"].toString(), "Entrance");
    EXPECT_EQ(object["type"].toString(), "camera");
    EXPECT_EQ(object["logicalId"].toInt(), resource.logicalId);
}

TEST_F(JsApiTypesTest, listOfResourcesIsPassedToPageAsArray)
{
    const QList<jsapi::Resource> resources{camera("Entrance"), camera("Parking")};

    const auto array = QVariant::fromValue(resources).value<QVariantList>();

    ASSERT_EQ(array.size(), resources.size());
    EXPECT_EQ(array[0].toMap()["name"].toString(), "Entrance");
    EXPECT_EQ(array[1].toMap()["name"].toString(), "Parking");
}

TEST_F(JsApiTypesTest, resultWithErrorIsPassedToPageAsObject)
{
    const jsapi::ResourceResult result{jsapi::Error::failed("No such resource"), {}};

    const auto object = QVariant::fromValue(result).value<QVariantMap>();

    const auto error = object["error"].toMap();
    EXPECT_EQ(error["code"].toInt(), jsapi::Globals::failed);
    EXPECT_EQ(error["description"].toString(), "No such resource");
}

TEST_F(JsApiTypesTest, objectOfPageIsAcceptedAsStructure)
{
    const QVariantMap object{{"code", jsapi::Globals::denied}, {"description", "Not allowed"}};

    const auto error = QVariant(object).value<jsapi::Error>();

    EXPECT_EQ(error.code, jsapi::Globals::denied);
    EXPECT_EQ(error.description, "Not allowed");
}

} // namespace nx::vms::client::core::test
