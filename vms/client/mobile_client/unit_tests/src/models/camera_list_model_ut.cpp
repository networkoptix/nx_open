// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <memory>

#include <gtest/gtest.h>

#include <QtCore/QStringList>

#include <core/resource_management/resource_pool.h>
#include <models/camera_list_model.h>
#include <nx/vms/client/core/client_core_globals.h>
#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/system_context.h>
#include <nx/vms/client/mobile/test_support/test_context.h>
#include <nx/vms/common/test_support/resource/resource_pool_test_helper.h>

namespace nx::vms::client::mobile::test {

/**
 * The contexts of the unit tests have no watcher of the available cameras, like the cross-system
 * ones, so the cameras are taken from their pools.
 */
class CameraListModelTest: public ApplicationContextBasedTest
{
protected:
    virtual void SetUp() override
    {
        ApplicationContextBasedTest::SetUp();

        otherSiteContext.reset(
            appContext()->createSystemContext(core::SystemContext::Mode::unitTests));
        otherSite = std::make_unique<QnResourcePoolTestHelper>(otherSiteContext.get());

        model = std::make_unique<QnCameraListModel>();
    }

    virtual void TearDown() override
    {
        model.reset();
        otherSite.reset();
        otherSiteContext.reset();
        ApplicationContextBasedTest::TearDown();
    }

    QStringList cameraNames() const
    {
        QStringList result;
        for (int row = 0; row < model->rowCount(); ++row)
            result.append(model->index(row, 0).data(core::ResourceNameRole).toString());
        return result;
    }

protected:
    std::unique_ptr<core::SystemContext> otherSiteContext;
    std::unique_ptr<QnResourcePoolTestHelper> otherSite;
    std::unique_ptr<QnCameraListModel> model;
};

TEST_F(CameraListModelTest, camerasOfCurrentSiteAreListedByDefault)
{
    addCamera("Camera");
    otherSite->addCamera("Other site camera");

    ASSERT_EQ(cameraNames(), QStringList{"Camera"});
}

TEST_F(CameraListModelTest, camerasOfGivenSiteAreListed)
{
    addCamera("Camera");
    otherSite->addCamera("Other site camera");

    model->setSystemContext(otherSiteContext.get());

    ASSERT_EQ(cameraNames(), QStringList{"Other site camera"});
}

TEST_F(CameraListModelTest, camerasOfCurrentSiteAreListedWhenSiteIsNotGivenAnymore)
{
    addCamera("Camera");
    otherSite->addCamera("Other site camera");
    model->setSystemContext(otherSiteContext.get());

    model->setSystemContext(nullptr);

    ASSERT_EQ(cameraNames(), QStringList{"Camera"});
}

TEST_F(CameraListModelTest, camerasOfCurrentSiteAreListedAfterGivenSiteIsDestroyed)
{
    addCamera("Camera");
    otherSite->addCamera("Other site camera");
    model->setSystemContext(otherSiteContext.get());

    // E.g. the Site is lost while its camera is shown, then a camera of the current one is opened.
    otherSiteContext->resourcePool()->clear(/*notify*/ true);
    otherSite.reset();
    otherSiteContext.reset();
    ASSERT_EQ(cameraNames(), QStringList{});
    model->setSystemContext(systemContext());

    ASSERT_EQ(cameraNames(), QStringList{"Camera"});
}

TEST_F(CameraListModelTest, camerasAddedToGivenSiteAreListed)
{
    model->setSystemContext(otherSiteContext.get());

    otherSite->addCamera("Other site camera");
    addCamera("Camera");

    ASSERT_EQ(cameraNames(), QStringList{"Other site camera"});
}

TEST_F(CameraListModelTest, camerasRemovedFromGivenSiteAreNotListed)
{
    const auto camera = otherSite->addCamera("Other site camera");
    model->setSystemContext(otherSiteContext.get());

    otherSiteContext->resourcePool()->removeResource(camera);

    ASSERT_EQ(cameraNames(), QStringList{});
}

} // namespace nx::vms::client::mobile::test
