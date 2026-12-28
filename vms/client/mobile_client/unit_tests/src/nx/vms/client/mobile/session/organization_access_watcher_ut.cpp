// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <chrono>
#include <memory>

#include <gtest/gtest.h>

#include <nx/vms/client/mobile/session/organization_access_watcher.h>
#include <nx/vms/client/mobile/test_support/test_organization_cloud.h>

namespace nx::vms::client::mobile::test {

namespace {

using namespace std::chrono;

const nx::Uuid kOrganizationId("6c4b1a5e-0f43-4b8e-9a43-3f7d5e2b9a01");

constexpr auto kCheckPeriod = 10ms;

} // namespace

class OrganizationAccessWatcherTest: public ::testing::Test
{
protected:
    OrganizationAccessWatcherTest() { givenWatcher(); }

    void givenWatcher()
    {
        watcher = std::make_unique<TestOrganizationAccessWatcher>(
            kOrganizationId, &requests, kCheckPeriod);

        QObject::connect(
            watcher.get(), &OrganizationAccessWatcher::accessLost, [this]() { ++lostCount; });
    }

    /** Waits for the next access check, which is not answered yet. */
    void waitForCheck()
    {
        const int count = requests.count;
        ASSERT_TRUE(waitFor([this, count]() { return requests.count > count; }));
    }

protected:
    TestAccessRequests requests;
    std::unique_ptr<OrganizationAccessWatcher> watcher;
    int lostCount = 0;
};

TEST_F(OrganizationAccessWatcherTest, accessIsCheckedAfterCreation)
{
    // The check is posted, so its result can't be missed by the creator of the watcher.
    EXPECT_EQ(requests.count, 0);

    processEvents();

    EXPECT_EQ(requests.count, 1);
    EXPECT_EQ(lostCount, 0);
}

TEST_F(OrganizationAccessWatcherTest, deniedAccessIsLost)
{
    waitForCheck();

    requests.reply(/*canLogIn*/ false);

    EXPECT_EQ(lostCount, 1);
}

TEST_F(OrganizationAccessWatcherTest, grantedAccessIsKept)
{
    waitForCheck();

    requests.reply(/*canLogIn*/ true);

    EXPECT_EQ(lostCount, 0);
}

TEST_F(OrganizationAccessWatcherTest, unknownAccessIsSkipped)
{
    waitForCheck();

    // E.g. the Cloud is offline.
    requests.reply(/*canLogIn*/ std::nullopt);
    EXPECT_EQ(lostCount, 0);

    // The access is checked again later.
    waitForCheck();
    requests.reply(/*canLogIn*/ false);
    EXPECT_EQ(lostCount, 1);
}

TEST_F(OrganizationAccessWatcherTest, accessIsCheckedPeriodically)
{
    for (int i = 0; i < 3; ++i)
    {
        waitForCheck();
        requests.reply(/*canLogIn*/ true);
    }

    EXPECT_EQ(requests.count, 3);
    EXPECT_EQ(lostCount, 0);
}

TEST_F(OrganizationAccessWatcherTest, checkIsNotRepeatedUntilAnswered)
{
    waitForCheck();

    processEvents(5 * kCheckPeriod);

    EXPECT_EQ(requests.count, 1);
}

TEST_F(OrganizationAccessWatcherTest, accessIsNotCheckedAfterItIsLost)
{
    waitForCheck();
    requests.reply(/*canLogIn*/ false);
    const int count = requests.count;

    processEvents(5 * kCheckPeriod);

    EXPECT_EQ(requests.count, count);
}

TEST_F(OrganizationAccessWatcherTest, stoppedWatcherNeitherChecksNorReports)
{
    waitForCheck();

    watcher->stop();
    requests.reply(/*canLogIn*/ false);
    const int count = requests.count;
    processEvents(5 * kCheckPeriod);

    EXPECT_EQ(lostCount, 0);
    EXPECT_EQ(requests.count, count);
}

TEST_F(OrganizationAccessWatcherTest, answerToDestroyedWatcherIsIgnored)
{
    waitForCheck();

    watcher.reset();
    requests.reply(/*canLogIn*/ false);

    EXPECT_EQ(lostCount, 0);
}

} // namespace nx::vms::client::mobile::test
