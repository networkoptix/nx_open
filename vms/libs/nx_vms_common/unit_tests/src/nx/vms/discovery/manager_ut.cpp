// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <core/resource/media_server_resource.h>
#include <core/resource_management/resource_pool.h>
#include <nx/vms/common/application_context.h>
#include <nx/vms/common/test_support/test_context.h>
#include <nx/vms/discovery/manager.h>

namespace nx::vms::discovery::test {

class DiscoveryManager: public testing::Test
{
protected:
    virtual void TearDown() override { m_poolHelper.clear(); }

    QnMediaServerResourcePtr addServer() { return m_poolHelper.addServer(); }
    QnResourcePool* resourcePool() const { return m_context.systemContext()->resourcePool(); }

private:
    // Must exist before the System Context, and the Manager's threads use it.
    nx::vms::common::ApplicationContext m_appContext{nx::vms::api::PeerType::desktopClient};
    nx::vms::common::test::Context m_context;
    QnResourcePoolTestHelper m_poolHelper{m_context.systemContext()};
};

// The Manager must not keep servers resources.
TEST_F(DiscoveryManager, serversAreReleasedWhenResourcePoolIsCleared)
{
    Manager manager;

    auto serverAddedBeforeStart = addServer();
    manager.start(resourcePool());
    auto serverAddedAfterStart = addServer();

    const auto weakServerAddedBeforeStart = serverAddedBeforeStart.toWeakRef();
    const auto weakServerAddedAfterStart = serverAddedAfterStart.toWeakRef();
    serverAddedBeforeStart.reset();
    serverAddedAfterStart.reset();

    // That is what the Resource Pool destructor does: no removal notifications are sent.
    resourcePool()->clear(/*notify*/ false);

    EXPECT_TRUE(weakServerAddedBeforeStart.isNull());
    EXPECT_TRUE(weakServerAddedAfterStart.isNull());
}

} // namespace nx::vms::discovery::test
