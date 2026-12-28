// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <memory>

#include <gtest/gtest.h>

#include <QtCore/QCoreApplication>
#include <QtCore/QDeadlineTimer>

#include <core/resource_management/resource_pool.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/cross_system/cross_system_camera_resource.h>
#include <nx/vms/client/core/media/chunk_provider.h>
#include <nx/vms/client/core/network/certificate_cache.h>
#include <nx/vms/client/core/network/remote_connection.h>
#include <nx/vms/client/core/system_context.h>

namespace nx::vms::client::core::test {

using namespace std::chrono;

/** The camera belongs to a Site which is not connected until the test connects it. */
class ChunkProviderTest: public ::testing::Test
{
protected:
    ChunkProviderTest()
    {
        systemContext.reset(appContext.createSystemContext(SystemContext::Mode::unitTests));
        appContext.addSystemContext(systemContext.get());

        camera.reset(new CrossSystemCameraResource(
            /*systemId*/ nx::Uuid::createUuid().toSimpleString(),
            nx::Uuid::createUuid(),
            "Camera",
            /*typeId*/ {}));
        systemContext->resourcePool()->addResource(camera);
    }

    ~ChunkProviderTest()
    {
        chunkProvider.reset();
        camera.reset();

        // The application context destroys the Site which is removed from it.
        appContext.removeSystemContext(systemContext.release());
    }

    void whenCameraIsOpened()
    {
        chunkProvider->setProperty("resource", QVariant::fromValue(camera.get()));
        ASSERT_EQ(chunkProvider->resource(), camera);
    }

    /** No server listens to the address, so all requests fail. */
    void whenSiteIsConnected()
    {
        nx::vms::api::ModuleInformation moduleInformation;
        moduleInformation.id = nx::Uuid::createUuid();

        ConnectionInfo connectionInfo;
        connectionInfo.address = nx::network::SocketAddress::anyPrivateAddress;

        systemContext->setConnection(std::make_shared<RemoteConnection>(
            nx::vms::api::PeerType::mobileClient,
            moduleInformation,
            connectionInfo,
            /*sessionTokenExpirationTime*/ std::nullopt,
            std::make_shared<CertificateCache>(),
            Qn::SerializationFormat::json,
            /*auditId*/ nx::Uuid::createUuid(),
            systemContext.get()));
    }

    ApplicationContext appContext{
        ApplicationContext::Mode::unitTests, Qn::SerializationFormat::json};
    std::unique_ptr<SystemContext> systemContext;
    CrossSystemCameraResourcePtr camera;
    std::unique_ptr<ChunkProvider> chunkProvider = std::make_unique<ChunkProvider>();
};

// In the Organization mode a camera of an offline or unauthorized Site can be opened.
TEST_F(ChunkProviderTest, cameraOfNotConnectedSiteHasNoChunks)
{
    whenCameraIsOpened();

    EXPECT_FALSE(chunkProvider->hasChunks());
    EXPECT_EQ(chunkProvider->bottomBound(), -1);
}

TEST_F(ChunkProviderTest, chunksAreRequestedWhenSiteIsConnected)
{
    whenCameraIsOpened();
    ASSERT_TRUE(chunkProvider->isLoading());

    whenSiteIsConnected();

    // The loading is finished only by a reply, which is a failure here.
    const QDeadlineTimer deadline(10s);
    while (chunkProvider->isLoading() && !deadline.hasExpired())
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    EXPECT_FALSE(chunkProvider->isLoading());
}

} // namespace nx::vms::client::core::test
