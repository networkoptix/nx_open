// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <QtTest/QTest>

#include <nx/vms/client/desktop/system_logon/logic/last_cloud_system_reconnect.h>

namespace nx::vms::client::desktop {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr auto kTimeout = 10ms;

/** Long enough for the timeout to fire if the timer is running. */
constexpr int kNoTimeoutWaitMs = 100;

/** Upper limit of waiting for the timeout which is expected to fire. */
constexpr int kTimeoutWaitMs = 5000;

const QString kSystemId = "cloud-system-1";
const QString kOtherSystemId = "cloud-system-2";

} // namespace

class LastCloudSystemReconnectTest: public ::testing::Test
{
protected:
    LastCloudSystemReconnectTest()
    {
        reconnect.setTimeoutHandler(&context,
            [this]()
            {
                ++timeoutCount;
                pendingOnTimeout = reconnect.isPending();
                systemIdOnTimeout = reconnect.systemId();
            });
    }

    QObject context;
    LastCloudSystemReconnect reconnect{kTimeout};
    int timeoutCount = 0;
    bool pendingOnTimeout = true;
    QString systemIdOnTimeout;
};

TEST_F(LastCloudSystemReconnectTest, notPendingInitially)
{
    ASSERT_FALSE(reconnect.isPending());
    ASSERT_FALSE(reconnect.isWaitingForLogin());
    ASSERT_FALSE(reconnect.isWaitingForSystem());
    ASSERT_TRUE(reconnect.systemId().isEmpty());
}

TEST_F(LastCloudSystemReconnectTest, systemIdKeptUntilNextLogin)
{
    reconnect.startLogin(kSystemId);
    ASSERT_EQ(reconnect.systemId(), kSystemId);

    // The same sequence as after a successful cloud login without a session.
    reconnect.finish();
    reconnect.startWaitingForSystem();
    ASSERT_EQ(reconnect.systemId(), kSystemId);

    reconnect.startLogin(kOtherSystemId);
    ASSERT_EQ(reconnect.systemId(), kOtherSystemId);

    reconnect.startLogin(/*systemId*/ {});
    ASSERT_TRUE(reconnect.systemId().isEmpty());
}

TEST_F(LastCloudSystemReconnectTest, pendingWhileWaitingForLogin)
{
    reconnect.startLogin(kSystemId);
    ASSERT_TRUE(reconnect.isPending());
    ASSERT_TRUE(reconnect.isWaitingForLogin());
    ASSERT_FALSE(reconnect.isWaitingForSystem());
}

TEST_F(LastCloudSystemReconnectTest, pendingWhileWaitingForSystem)
{
    reconnect.startLogin(kSystemId);
    reconnect.startWaitingForSystem();
    ASSERT_TRUE(reconnect.isPending());
    ASSERT_FALSE(reconnect.isWaitingForLogin());
    ASSERT_TRUE(reconnect.isWaitingForSystem());
}

TEST_F(LastCloudSystemReconnectTest, notPendingAfterFinish)
{
    reconnect.startLogin(kSystemId);
    reconnect.finish();
    ASSERT_FALSE(reconnect.isPending());
    ASSERT_FALSE(reconnect.isWaitingForLogin());
    ASSERT_FALSE(reconnect.isWaitingForSystem());

    reconnect.startWaitingForSystem();
    reconnect.finish();
    ASSERT_FALSE(reconnect.isPending());
    ASSERT_FALSE(reconnect.isWaitingForSystem());
}

TEST_F(LastCloudSystemReconnectTest, timeoutWhileWaitingForSystem)
{
    reconnect.startLogin(kSystemId);
    reconnect.startWaitingForSystem();

    ASSERT_TRUE(QTest::qWaitFor([this]() { return timeoutCount > 0; }, kTimeoutWaitMs));
    ASSERT_FALSE(pendingOnTimeout);
    ASSERT_EQ(systemIdOnTimeout, kSystemId);
    ASSERT_FALSE(reconnect.isPending());
    ASSERT_FALSE(reconnect.isWaitingForSystem());

    // The timer is single-shot.
    QTest::qWait(kNoTimeoutWaitMs);
    ASSERT_EQ(timeoutCount, 1);
}

TEST_F(LastCloudSystemReconnectTest, noTimeoutWhileWaitingForLogin)
{
    reconnect.startLogin(kSystemId);

    QTest::qWait(kNoTimeoutWaitMs);
    ASSERT_EQ(timeoutCount, 0);
    ASSERT_TRUE(reconnect.isPending());
}

TEST_F(LastCloudSystemReconnectTest, loginStopsWaitingForSystem)
{
    reconnect.startWaitingForSystem();
    reconnect.startLogin(kSystemId);
    ASSERT_TRUE(reconnect.isPending());
    ASSERT_FALSE(reconnect.isWaitingForSystem());

    QTest::qWait(kNoTimeoutWaitMs);
    ASSERT_EQ(timeoutCount, 0);
    ASSERT_TRUE(reconnect.isPending());
}

TEST_F(LastCloudSystemReconnectTest, finishStopsWaitingForSystem)
{
    reconnect.startWaitingForSystem();
    reconnect.finish();

    QTest::qWait(kNoTimeoutWaitMs);
    ASSERT_EQ(timeoutCount, 0);
    ASSERT_FALSE(reconnect.isPending());
}

} // namespace test
} // namespace nx::vms::client::desktop
