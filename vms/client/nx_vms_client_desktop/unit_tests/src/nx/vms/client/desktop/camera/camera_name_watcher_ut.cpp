// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <vector>

#include <gtest/gtest.h>

#include <core/resource_management/resource_pool.h>
#include <nx/utils/scoped_connections.h>
#include <nx/vms/client/desktop/camera/camera_name_watcher.h>
#include <nx/vms/client/desktop/system_context.h>
#include <nx/vms/client/desktop/test_support/test_context.h>
#include <nx/vms/common/resource/camera_resource_stub.h>

namespace nx::vms::client::desktop::test {

class CameraNameWatcherTest: public ContextBasedTest
{
protected:
    virtual void SetUp() override
    {
        ContextBasedTest::SetUp();
        connections << QObject::connect(watcher(),
            &CameraNameWatcher::cameraNameChanged,
            [this](nx::Uuid cameraId) { changedIds.push_back(cameraId); });
    }

    CameraNameWatcher* watcher() const { return systemContext()->cameraNameWatcher(); }

    nx::CameraResourceStubPtr addNamedCamera(const QString& name)
    {
        const auto camera = createCamera();
        camera->setName(name);
        resourcePool()->addResource(camera);
        return camera;
    }

    std::vector<nx::Uuid> changedIds;
    nx::utils::ScopedConnections connections;
};

TEST_F(CameraNameWatcherTest, returnsCameraName)
{
    const auto camera = addNamedCamera("Entrance");

    EXPECT_EQ(watcher()->getCameraName(camera->getId()), "Entrance");
}

TEST_F(CameraNameWatcherTest, unknownCameraIsReportedAsRemoved)
{
    EXPECT_EQ(watcher()->getCameraName(nx::Uuid::createUuid()), "<Removed camera>");
}

TEST_F(CameraNameWatcherTest, renameOfWatchedCameraIsReported)
{
    const auto camera = addNamedCamera("Entrance");
    watcher()->getCameraName(camera->getId());

    camera->setName("Lobby");

    EXPECT_EQ(changedIds, std::vector<nx::Uuid>{camera->getId()});
    EXPECT_EQ(watcher()->getCameraName(camera->getId()), "Lobby");
}

TEST_F(CameraNameWatcherTest, renameOfUnwatchedCameraIsNotReported)
{
    const auto camera = addNamedCamera("Entrance");

    camera->setName("Lobby");

    EXPECT_TRUE(changedIds.empty());
    EXPECT_EQ(watcher()->getCameraName(camera->getId()), "Lobby");
}

TEST_F(CameraNameWatcherTest, removedCameraIsNoLongerWatched)
{
    const auto removed = addNamedCamera("Entrance");
    const auto kept = addNamedCamera("Parking");
    watcher()->getCameraName(removed->getId());
    watcher()->getCameraName(kept->getId());

    resourcePool()->removeResource(removed);
    removed->setName("Lobby");
    kept->setName("Garage");

    EXPECT_EQ(changedIds, std::vector<nx::Uuid>{kept->getId()});
    EXPECT_EQ(watcher()->getCameraName(removed->getId()), "<Removed camera>");
    EXPECT_EQ(watcher()->getCameraName(kept->getId()), "Garage");
}

TEST_F(CameraNameWatcherTest, cameraAddedBackIsWatchedAgain)
{
    const auto removed = addNamedCamera("Entrance");
    watcher()->getCameraName(removed->getId());
    resourcePool()->removeResource(removed);

    // After a reconnect the camera comes back as a new resource with the same id.
    const auto camera = createCamera();
    camera->setIdUnsafe(removed->getId());
    camera->setName("Entrance");
    resourcePool()->addResource(camera);

    EXPECT_EQ(watcher()->getCameraName(camera->getId()), "Entrance");
    camera->setName("Lobby");

    EXPECT_EQ(changedIds, std::vector<nx::Uuid>{camera->getId()});
}

} // namespace nx::vms::client::desktop::test
