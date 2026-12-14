// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <memory>

#include <gtest/gtest.h>

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtTest/QSignalSpy>

#include <core/resource/layout_resource.h>
#include <core/resource/media_server_resource.h>
#include <core/resource/webpage_resource.h>
#include <core/resource_management/resource_pool.h>
#include <nx/vms/api/data/user_group_data.h>
#include <nx/vms/api/types/access_rights_types.h>
#include <nx/vms/client/core/access/access_controller.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/jsapi/globals.h>
#include <nx/vms/client/core/jsapi/resources.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/common/test_support/test_context.h>

namespace nx::vms::client::core::test {

namespace {

using jsapi::Globals;
using jsapi::ResourceType;
using jsapi::ResourceUniqueId;

/** The client with a single Site, which has no connection to its servers. */
class Context
{
public:
    Context()
    {
        m_systemContext.reset(m_appContext.createSystemContext(SystemContext::Mode::unitTests));
        m_appContext.addSystemContext(m_systemContext.get());
    }

    // The application context destroys the Site which is removed from it.
    ~Context() { m_appContext.removeSystemContext(m_systemContext.release()); }

    SystemContext* systemContext() const { return m_systemContext.get(); }

private:
    ApplicationContext m_appContext{
        ApplicationContext::Mode::unitTests, Qn::SerializationFormat::json};
    std::unique_ptr<SystemContext> m_systemContext;
};

} // namespace

class JsApiResourcesTest: public common::test::GenericContextBasedTest<Context>
{
protected:
    virtual void TearDown() override
    {
        systemContext()->accessController()->setUser({});
        GenericContextBasedTest::TearDown();
    }

    /** The user who can do everything with every resource. */
    void loginAsAdministrator()
    {
        systemContext()->accessController()->setUser(addUser(api::kAdministratorsGroupId));
    }

    /** The user who can do only what the test lets them. */
    QnUserResourcePtr loginAsCustomUser()
    {
        const auto user = addUser("custom_user");
        systemContext()->accessController()->setUser(user);
        return user;
    }

    static QString idOf(const QnResourcePtr& resource) { return ResourceUniqueId::from(resource); }

    static QString idOfNothing()
    {
        ResourceUniqueId result;
        result.id = nx::Uuid::createUuid();
        return result;
    }

    QStringList idsOfAvailable() const
    {
        QStringList result;
        for (const auto& resource: resources.resources())
            result.push_back(resource.id);
        return result;
    }

    /** The type as the page sees it, undefined if the page cannot get the resource. */
    ResourceType typeOf(const QnResourcePtr& resource) const
    {
        return resources.resource(idOf(resource)).resource.type;
    }

    bool isAvailable(const QnResourcePtr& resource) const
    {
        return resources.resource(idOf(resource)).error.code == Globals::success;
    }

    jsapi::Resources resources;
};

TEST_F(JsApiResourcesTest, nothingIsAvailableWhenNobodyIsLoggedIn)
{
    const auto camera = addCamera();

    EXPECT_TRUE(resources.resources().isEmpty());
    EXPECT_FALSE(isAvailable(camera));
}

TEST_F(JsApiResourcesTest, userGetsOnlyResourcesWhichTheyCanView)
{
    const auto user = loginAsCustomUser();
    const auto allowedCamera = addCamera();
    const auto otherCamera = addCamera();
    setupAccessToResourceForUser(user, allowedCamera, api::AccessRight::view);

    EXPECT_EQ(idsOfAvailable(), QStringList{idOf(allowedCamera)});
    EXPECT_TRUE(isAvailable(allowedCamera));
    EXPECT_FALSE(isAvailable(otherCamera));
}

TEST_F(JsApiResourcesTest, resourceIsDescribed)
{
    loginAsAdministrator();
    const auto camera = addCamera();
    camera->setName("Entrance");

    const auto result = resources.resource(idOf(camera));

    EXPECT_EQ(result.error.code, Globals::success);
    EXPECT_EQ(QString(result.resource.id), idOf(camera));
    EXPECT_EQ(result.resource.name, "Entrance");
    EXPECT_EQ(result.resource.type, ResourceType::camera);
}

TEST_F(JsApiResourcesTest, typeOfResourceIsReported)
{
    loginAsAdministrator();

    EXPECT_EQ(typeOf(addCamera()), ResourceType::camera);
    EXPECT_EQ(typeOf(addVirtualCamera("virtual camera")), ResourceType::virtual_camera);
    EXPECT_EQ(typeOf(addIOModule("io module")), ResourceType::io_module);
    EXPECT_EQ(typeOf(addServer()), ResourceType::server);
    EXPECT_EQ(typeOf(addWebPage()), ResourceType::web_page);
    EXPECT_EQ(typeOf(addLayout()), ResourceType::layout);
}

TEST_F(JsApiResourcesTest, unknownResourceIsNotFound)
{
    loginAsAdministrator();

    const auto result = resources.resource(idOfNothing());

    EXPECT_EQ(result.error.code, Globals::failed);
    EXPECT_EQ(result.resource.type, ResourceType::undefined);
}

TEST_F(JsApiResourcesTest, idWithoutSiteMeansCurrentSite)
{
    loginAsAdministrator();
    const auto camera = addCamera();

    const auto result = resources.resource(camera->getId().toString());

    EXPECT_EQ(result.error.code, Globals::success);
    EXPECT_EQ(QString(result.resource.id), idOf(camera));
}

TEST_F(JsApiResourcesTest, userIsNotAvailable)
{
    loginAsAdministrator();
    const auto user = addUser("other_user");

    EXPECT_FALSE(isAvailable(user));
    EXPECT_FALSE(idsOfAvailable().contains(idOf(user)));
}

TEST_F(JsApiResourcesTest, layoutIsAvailableOnlyWhenSaved)
{
    loginAsAdministrator();
    const auto layout = addLayout();

    layout->addFlags(Qn::local);
    EXPECT_FALSE(isAvailable(layout));

    layout->removeFlags(Qn::local);
    EXPECT_TRUE(isAvailable(layout));
}

TEST_F(JsApiResourcesTest, mediaStreamIsWhatDeviceOrVideoFileHas)
{
    loginAsAdministrator();

    EXPECT_TRUE(resources.hasMediaStream(idOf(addCamera())));
    EXPECT_TRUE(resources.hasMediaStream(idOf(addVirtualCamera("virtual camera"))));
    EXPECT_TRUE(resources.hasMediaStream(idOf(addIOModule("io module"))));

    EXPECT_FALSE(resources.hasMediaStream(idOf(addServer())));
    EXPECT_FALSE(resources.hasMediaStream(idOf(addWebPage())));
    EXPECT_FALSE(resources.hasMediaStream(idOf(addLayout())));
    EXPECT_FALSE(resources.hasMediaStream(idOfNothing()));
}

TEST_F(JsApiResourcesTest, mediaStreamOfUnavailableResourceIsNotReported)
{
    loginAsCustomUser();

    EXPECT_FALSE(resources.hasMediaStream(idOf(addCamera())));
}

// The parameters are checked on a web page: it keeps them where the resources of a Site do, while
// a camera of the tests keeps them in itself.

TEST_F(JsApiResourcesTest, parameterIsReadAsJsonValue)
{
    loginAsAdministrator();
    const auto webPage = addWebPage();
    webPage->setProperty("example", R"({"enabled": true, "channels": [1, 2]})");

    const auto result = resources.parameter(idOf(webPage), "example");

    EXPECT_EQ(result.error.code, Globals::success);
    ASSERT_TRUE(result.value.isObject());
    EXPECT_EQ(result.value["enabled"], QJsonValue(true));
    EXPECT_EQ(result.value["channels"], QJsonValue(QJsonArray{1, 2}));
}

TEST_F(JsApiResourcesTest, parameterWhichIsNotJsonIsReadAsString)
{
    loginAsAdministrator();
    const auto webPage = addWebPage();
    webPage->setProperty("example", "just a text");

    const auto result = resources.parameter(idOf(webPage), "example");

    EXPECT_EQ(result.error.code, Globals::success);
    EXPECT_EQ(result.value, QJsonValue("just a text"));
}

TEST_F(JsApiResourcesTest, parameterWhichResourceDoesNotHaveIsError)
{
    loginAsAdministrator();
    const auto webPage = addWebPage();

    const auto result = resources.parameter(idOf(webPage), "example");

    EXPECT_EQ(result.error.code, Globals::invalid_args);
    EXPECT_FALSE(result.error.description.isEmpty());
}

TEST_F(JsApiResourcesTest, parametersOfUnavailableResourceAreNotRead)
{
    loginAsCustomUser();
    const auto webPage = addWebPage();
    webPage->setProperty("example", "value");

    EXPECT_EQ(resources.parameter(idOf(webPage), "example").error.code, Globals::invalid_args);
    EXPECT_EQ(resources.parameterNames(idOf(webPage)).error.code, Globals::invalid_args);
}

TEST_F(JsApiResourcesTest, namesOfParametersAreListed)
{
    loginAsAdministrator();
    const auto webPage = addWebPage();
    webPage->setProperty("example", "value");
    webPage->setProperty("another", "value");

    const auto result = resources.parameterNames(idOf(webPage));

    EXPECT_EQ(result.error.code, Globals::success);
    ASSERT_TRUE(result.value.isArray());
    EXPECT_TRUE(result.value.toArray().contains("example"));
    EXPECT_TRUE(result.value.toArray().contains("another"));
}

TEST_F(JsApiResourcesTest, setParameterIsReadBack)
{
    loginAsAdministrator();
    const auto webPage = addWebPage();
    const QJsonValue value(QJsonObject{{"enabled", true}});

    // There is no server to save the value to, so the result of the call is not checked.
    resources.setParameter(idOf(webPage), "example", value);

    EXPECT_EQ(resources.parameter(idOf(webPage), "example").value, value);
}

TEST_F(JsApiResourcesTest, stringSetAsParameterIsReadBackAsString)
{
    loginAsAdministrator();
    const auto webPage = addWebPage();

    resources.setParameter(idOf(webPage), "example", "true");

    EXPECT_EQ(resources.parameter(idOf(webPage), "example").value, QJsonValue("true"));
}

TEST_F(JsApiResourcesTest, parameterIsNotSetByUserWhoCannotChangeResource)
{
    const auto user = loginAsCustomUser();
    const auto webPage = addWebPage();
    setupAccessToResourceForUser(user, webPage, api::AccessRight::view);

    const auto error = resources.setParameter(idOf(webPage), "example", "value");

    EXPECT_EQ(error.code, Globals::denied);
    EXPECT_TRUE(webPage->getProperty("example").isNull());
}

TEST_F(JsApiResourcesTest, parameterOfUnavailableResourceIsNotSet)
{
    loginAsCustomUser();
    const auto webPage = addWebPage();

    const auto error = resources.setParameter(idOf(webPage), "example", "value");

    EXPECT_EQ(error.code, Globals::invalid_args);
    EXPECT_TRUE(webPage->getProperty("example").isNull());
}

TEST_F(JsApiResourcesTest, pageIsToldAboutNewAvailableResource)
{
    loginAsAdministrator();
    QSignalSpy added(&resources, &jsapi::Resources::added);

    const auto camera = addCamera();

    ASSERT_EQ(added.size(), 1);
    const auto description = added[0][0].value<jsapi::Resource>();
    EXPECT_EQ(QString(description.id), idOf(camera));
    EXPECT_EQ(description.type, ResourceType::camera);
}

TEST_F(JsApiResourcesTest, pageIsNotToldAboutNewUnavailableResource)
{
    loginAsCustomUser();
    QSignalSpy added(&resources, &jsapi::Resources::added);

    addCamera();

    EXPECT_TRUE(added.empty());
}

TEST_F(JsApiResourcesTest, pageIsToldAboutRemovedResource)
{
    loginAsAdministrator();
    const auto camera = addCamera();
    const auto cameraId = idOf(camera);
    QSignalSpy removed(&resources, &jsapi::Resources::removed);

    resourcePool()->removeResource(camera);

    ASSERT_EQ(removed.size(), 1);
    EXPECT_EQ(removed[0][0].toString(), cameraId);
}

TEST(JsApiResourceIdTest, idIsRestoredFromItsString)
{
    ResourceUniqueId id;
    id.id = nx::Uuid::createUuid();
    id.localSystemId = nx::Uuid::createUuid();

    const ResourceUniqueId restored{QString(id)};

    EXPECT_EQ(restored.id, id.id);
    EXPECT_EQ(restored.localSystemId, id.localSystemId);
}

TEST(JsApiResourceIdTest, idWithoutSiteIsAccepted)
{
    const auto resourceId = nx::Uuid::createUuid();

    const ResourceUniqueId id{resourceId.toString()};

    EXPECT_EQ(id.id, resourceId);
    EXPECT_TRUE(id.localSystemId.isNull());
    EXPECT_FALSE(id.isNull());
}

TEST(JsApiResourceIdTest, textWhichIsNotIdMakesNullId)
{
    EXPECT_TRUE(ResourceUniqueId{QString("camera")}.isNull());
    EXPECT_TRUE(ResourceUniqueId{QString()}.isNull());
}

} // namespace nx::vms::client::core::test
