// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <memory>

#include <QtNetwork/QTcpServer>

#include <api/http_client_pool.h>
#include <core/resource_management/resource_pool.h>
#include <nx/network/socket_global.h>
#include <nx/vms/client/core/cross_system/cross_system_camera_resource.h>
#include <nx/vms/client/core/media/chunk_provider.h>
#include <nx/vms/client/core/network/certificate_cache.h>
#include <nx/vms/client/core/network/remote_connection.h>
#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/system_context.h>
#include <nx/vms/client/mobile/timeline/bookmark_content_watcher.h>

#include "../test_support/test_context.h"

namespace nx::vms::client::mobile::timeline::test {

class BookmarkContentWatcherTest: public mobile::test::ApplicationContextBasedTest
{
protected:
    static core::CrossSystemCameraResourcePtr addSiteCamera(core::SystemContext* site)
    {
        const core::CrossSystemCameraResourcePtr camera(new core::CrossSystemCameraResource(
            /*systemId*/ nx::Uuid::createUuid().toSimpleString(),
            nx::Uuid::createUuid(),
            "Camera",
            /*typeId*/ {}));
        site->resourcePool()->addResource(camera);
        return camera;
    }

    static void connectSite(core::SystemContext* site, const nx::network::SocketAddress& address)
    {
        nx::vms::api::ModuleInformation moduleInformation;
        moduleInformation.id = nx::Uuid::createUuid();

        site->setConnection(std::make_shared<core::RemoteConnection>(
            nx::vms::api::PeerType::mobileClient,
            moduleInformation,
            core::ConnectionInfo{.address = address},
            /*sessionTokenExpirationTime*/ std::nullopt,
            std::make_shared<core::CertificateCache>(),
            Qn::SerializationFormat::json,
            /*auditId*/ nx::Uuid::createUuid(),
            site));
    }

    /** Number of the requests made at once when the Site of an opened camera is connected. */
    int requestCountOnConnection(bool hasWatcher)
    {
        // Required for the HTTP pool of the Site.
        const nx::network::SocketGlobals::InitGuard socketGlobals;

        // Accepts the connections and never answers, so the requests stay in the pool.
        QTcpServer server;
        EXPECT_TRUE(server.listen(QHostAddress::LocalHost));

        const std::unique_ptr<core::SystemContext> site(
            appContext()->createSystemContext(core::SystemContext::Mode::crossSystem));
        const auto camera = addSiteCamera(site.get());

        core::ChunkProvider chunkProvider;
        chunkProvider.setProperty("resource", QVariant::fromValue(camera.get()));

        std::unique_ptr<BookmarkContentWatcher> watcher;
        if (hasWatcher)
            watcher = std::make_unique<BookmarkContentWatcher>(&chunkProvider);

        const auto pool = site->httpClientPool();
        const int oldCount = pool->size();
        connectSite(site.get(), {nx::network::HostAddress::localhost, server.serverPort()});
        return pool->size() - oldCount;
    }
};

// In the Organization mode a camera of an offline or unauthorized Site can be opened.
TEST_F(BookmarkContentWatcherTest, contentIsUnknownWhenSiteIsNotConnected)
{
    const auto camera = addSiteCamera(systemContext());

    core::ChunkProvider chunkProvider;
    chunkProvider.setProperty("resource", QVariant::fromValue(camera.get()));
    ASSERT_EQ(chunkProvider.resource(), camera);

    const BookmarkContentWatcher watcher(&chunkProvider);

    EXPECT_FALSE(watcher.hasContent().has_value());
}

TEST_F(BookmarkContentWatcherTest, contentIsRequestedOnceSiteIsConnected)
{
    // The other requests are made by the chunk provider.
    const int otherRequestCount = requestCountOnConnection(/*hasWatcher*/ false);

    EXPECT_EQ(requestCountOnConnection(/*hasWatcher*/ true), otherRequestCount + 1);
}

} // namespace nx::vms::client::mobile::timeline::test
