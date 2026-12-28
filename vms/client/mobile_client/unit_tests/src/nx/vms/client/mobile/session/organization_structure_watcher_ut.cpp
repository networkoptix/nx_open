// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <chrono>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include <nx/vms/client/core/network/cloud_api.h>
#include <nx/vms/client/mobile/session/organization_structure_watcher.h>
#include <nx/vms/client/mobile/test_support/test_organization_cloud.h>

namespace nx::vms::client::mobile::test {

namespace {

using namespace std::chrono;

using Folder = OrganizationStructureWatcher::Folder;
using FolderPath = OrganizationStructureWatcher::FolderPath;
using Structure = OrganizationStructureWatcher::Structure;
using Status = core::AbstractCloudStatusWatcher::Status;

const nx::Uuid kOrganizationId("6c4b1a5e-0f43-4b8e-9a43-3f7d5e2b9a01");
const nx::Uuid kFolderId("1a2b3c4d-0000-4000-8000-000000000001");
const nx::Uuid kSubfolderId("1a2b3c4d-0000-4000-8000-000000000002");
const nx::Uuid kOtherFolderId("1a2b3c4d-0000-4000-8000-000000000003");
const nx::Uuid kSiteId("5e6f7a8b-0000-4000-8000-000000000001");
const nx::Uuid kOtherSiteId("5e6f7a8b-0000-4000-8000-000000000002");

constexpr auto kUpdatePeriod = 10ms;

/** A Folder with a Subfolder, which has the Site, and the other top-level Folder. */
Structure nestedStructure()
{
    return {
        .folders =
            {
                {kFolderId, {.name = "Folder"}},
                {kSubfolderId, {.name = "Subfolder"}},
                {kOtherFolderId, {.name = "Other folder"}},
            },
        .siteFolderPaths =
            {
                {kSiteId.toSimpleString(), {kFolderId, kSubfolderId}},
                {kOtherSiteId.toSimpleString(), {}},
            },
    };
}

} // namespace

// ------------------------------------------------------------------------------------------------
// The structure made from the Cloud data.

TEST(OrganizationStructureTest, nestedFoldersAreFlattened)
{
    const std::vector<core::GroupStructure> groups{
        {
            .id = kFolderId,
            .name = "Folder",
            .children = {{.id = kSubfolderId, .name = "Subfolder", .parentId = kFolderId}},
        },
        {.id = kOtherFolderId, .name = "Other folder"},
    };

    const auto structure = OrganizationStructureWatcher::makeStructure(groups, /*sites*/ {});

    EXPECT_EQ(structure.folders,
        (std::map<nx::Uuid, Folder>{
            {kFolderId, {.name = "Folder"}},
            {kSubfolderId, {.name = "Subfolder"}},
            {kOtherFolderId, {.name = "Other folder"}},
        }));
}

TEST(OrganizationStructureTest, folderIsPlacedWhereItIsNested)
{
    // The nesting is what the Welcome Screen shows, not the parent id.
    const std::vector<core::GroupStructure> groups{
        {
            .id = kFolderId,
            .name = "Folder",
            .children = {{.id = kSubfolderId, .name = "Subfolder", .parentId = kOtherFolderId}},
        },
        {.id = kOtherFolderId, .name = "Other folder"},
    };
    const std::vector<core::SystemInOrganization> sites{
        {.systemId = kSiteId, .name = "Site", .groupId = kSubfolderId},
    };

    const auto structure = OrganizationStructureWatcher::makeStructure(groups, sites);

    EXPECT_EQ(structure.siteFolderPaths.at(kSiteId.toSimpleString()),
        (FolderPath{kFolderId, kSubfolderId}));
}

TEST(OrganizationStructureTest, repeatedFolderIsTakenOnce)
{
    const std::vector<core::GroupStructure> groups{
        {
            .id = kFolderId,
            .name = "Folder",
            .children = {{.id = kFolderId, .name = "Folder in itself"}},
        },
        {.id = kFolderId, .name = "Folder again"},
    };

    const auto structure = OrganizationStructureWatcher::makeStructure(groups, /*sites*/ {});

    EXPECT_EQ(structure.folders, (std::map<nx::Uuid, Folder>{{kFolderId, {.name = "Folder"}}}));
}

TEST(OrganizationStructureTest, siteFolderPathStartsAtTopLevelFolder)
{
    const std::vector<core::GroupStructure> groups{
        {
            .id = kFolderId,
            .name = "Folder",
            .children = {{.id = kSubfolderId, .name = "Subfolder"}},
        },
    };
    const std::vector<core::SystemInOrganization> sites{
        {.systemId = kSiteId, .name = "Site", .groupId = kSubfolderId},
        {.systemId = kOtherSiteId, .name = "Top-level site"},
    };

    const auto structure = OrganizationStructureWatcher::makeStructure(groups, sites);

    EXPECT_EQ(structure.siteFolderPaths,
        (std::map<QString, FolderPath>{
            {kSiteId.toSimpleString(), {kFolderId, kSubfolderId}},
            {kOtherSiteId.toSimpleString(), {}},
        }));
}

TEST(OrganizationStructureTest, siteInUnknownFolderIsAtTopLevel)
{
    const std::vector<core::GroupStructure> groups{{.id = kFolderId, .name = "Folder"}};
    const std::vector<core::SystemInOrganization> sites{
        {.systemId = kSiteId, .name = "Site", .groupId = kOtherFolderId},
    };

    const auto structure = OrganizationStructureWatcher::makeStructure(groups, sites);

    EXPECT_TRUE(structure.siteFolderPaths.at(kSiteId.toSimpleString()).empty());
}

// ------------------------------------------------------------------------------------------------
// The watcher with the Cloud status and the structure requests controlled by the test.

class OrganizationStructureWatcherTest: public ::testing::Test
{
protected:
    OrganizationStructureWatcherTest() { givenWatcher(); }

    void givenWatcher(milliseconds updatePeriod = kUpdatePeriod)
    {
        events.clear();
        watcher = std::make_unique<TestOrganizationStructureWatcher>(
            kOrganizationId, &cloudStatus, &requests, updatePeriod);

        QObject::connect(watcher.get(),
            &OrganizationStructureWatcher::loaded,
            [this]() { events.push_back("loaded"); });
        QObject::connect(watcher.get(),
            &OrganizationStructureWatcher::changed,
            [this]() { events.push_back("changed"); });
    }

    /** Waits for the next request, which is not answered yet. */
    void waitForRequest()
    {
        const int count = requests.count;
        ASSERT_TRUE(waitFor([this, count]() { return requests.count > count; }));
    }

    void givenStructure(const std::optional<Structure>& structure)
    {
        waitForRequest();
        requests.reply(structure);
    }

protected:
    TestCloudStatusWatcher cloudStatus;
    TestStructureRequests requests;
    std::unique_ptr<TestOrganizationStructureWatcher> watcher;

    /** Signals of the watcher in the order they are emitted. */
    QStringList events;
};

TEST_F(OrganizationStructureWatcherTest, structureIsRequestedAfterCreation)
{
    EXPECT_EQ(watcher->organizationId(), kOrganizationId);
    EXPECT_FALSE(watcher->isLoaded());

    // The request is posted, so its result can't be missed by the creator.
    EXPECT_EQ(requests.count, 0);
    processEvents();
    EXPECT_EQ(requests.organizationIds, std::vector<nx::Uuid>{kOrganizationId});
}

TEST_F(OrganizationStructureWatcherTest, receivedStructureIsLoaded)
{
    givenStructure(nestedStructure());

    EXPECT_TRUE(watcher->isLoaded());
    EXPECT_EQ(watcher->structure(), nestedStructure());
    EXPECT_EQ(events, QStringList({"changed", "loaded"}));
}

TEST_F(OrganizationStructureWatcherTest, unknownStructureIsLoadedToo)
{
    // E.g. the User has no access to the Folders: the Sites are to be shown without them.
    givenStructure(std::nullopt);

    EXPECT_TRUE(watcher->isLoaded());
    EXPECT_FALSE(watcher->isKnown());
    EXPECT_EQ(watcher->structure(), Structure());
    EXPECT_EQ(events, QStringList{"loaded"});
}

TEST_F(OrganizationStructureWatcherTest, structureIsKnownOnceReceived)
{
    givenStructure(std::nullopt);

    // Even the one without Folders, which is not reported as a change.
    givenStructure(Structure());
    EXPECT_TRUE(watcher->isKnown());

    // An unknown one later does not make it unknown.
    givenStructure(std::nullopt);
    EXPECT_TRUE(watcher->isKnown());
}

TEST_F(OrganizationStructureWatcherTest, unknownStructureIsNotRequestedByTimerWhileCloudIsOffline)
{
    cloudStatus.setStatus(Status::Offline);
    givenStructure(std::nullopt);

    // Not by the timer: it is requested once the Cloud is online.
    processEvents(5 * kUpdatePeriod);

    EXPECT_EQ(requests.count, 1);
}

TEST_F(OrganizationStructureWatcherTest, structureDataIsProvided)
{
    givenStructure(nestedStructure());

    EXPECT_EQ(watcher->folderName(kSubfolderId), "Subfolder");
    EXPECT_EQ(watcher->folderName(nx::Uuid::createUuid()), QString());
    EXPECT_EQ(
        watcher->siteFolderPath(kSiteId.toSimpleString()), (FolderPath{kFolderId, kSubfolderId}));
    EXPECT_TRUE(watcher->siteFolderPath(kOtherSiteId.toSimpleString()).empty());
    EXPECT_TRUE(watcher->siteFolderPath("unknown").empty());
}

TEST_F(OrganizationStructureWatcherTest, sameStructureIsNotReportedAgain)
{
    givenStructure(nestedStructure());
    events.clear();

    givenStructure(nestedStructure());

    EXPECT_TRUE(events.empty());
}

TEST_F(OrganizationStructureWatcherTest, changedStructureIsReported)
{
    givenStructure(nestedStructure());
    events.clear();

    auto renamed = nestedStructure();
    renamed.folders.at(kFolderId).name = "Renamed folder";
    givenStructure(renamed);

    EXPECT_EQ(watcher->folderName(kFolderId), "Renamed folder");
    EXPECT_EQ(events, QStringList{"changed"});
}

TEST_F(OrganizationStructureWatcherTest, unknownStructureKeepsKnownOne)
{
    givenStructure(nestedStructure());
    events.clear();

    // E.g. a request fails.
    givenStructure(std::nullopt);

    EXPECT_EQ(watcher->structure(), nestedStructure());
    EXPECT_TRUE(events.empty());
}

TEST_F(OrganizationStructureWatcherTest, structureIsRequestedPeriodically)
{
    // An unknown structure is requested again too, while the Cloud is online.
    givenStructure(std::nullopt);
    givenStructure(nestedStructure());
    givenStructure(nestedStructure());

    EXPECT_EQ(requests.count, 3);
}

TEST_F(OrganizationStructureWatcherTest, requestIsNotRepeatedUntilAnswered)
{
    waitForRequest();

    processEvents(5 * kUpdatePeriod);

    EXPECT_EQ(requests.count, 1);
}

TEST_F(OrganizationStructureWatcherTest, unknownStructureIsRequestedWhenCloudIsOnline)
{
    givenWatcher(/*updatePeriod*/ 1h);
    cloudStatus.setStatus(Status::Offline);
    givenStructure(std::nullopt);

    cloudStatus.setStatus(Status::Online);

    EXPECT_EQ(requests.count, 2);
}

TEST_F(OrganizationStructureWatcherTest, knownStructureIsNotRequestedWhenCloudIsOnline)
{
    givenWatcher(/*updatePeriod*/ 1h);
    givenStructure(nestedStructure());

    cloudStatus.setStatus(Status::Offline);
    cloudStatus.setStatus(Status::Online);

    EXPECT_EQ(requests.count, 1);
}

TEST_F(OrganizationStructureWatcherTest, stoppedWatcherNeitherRequestsNorChanges)
{
    givenStructure(nestedStructure());
    waitForRequest();
    events.clear();

    watcher->stop();
    auto renamed = nestedStructure();
    renamed.folders.at(kFolderId).name = "Renamed folder";
    requests.reply(renamed);
    processEvents(5 * kUpdatePeriod);
    cloudStatus.setStatus(Status::Offline);
    cloudStatus.setStatus(Status::Online);

    // The known structure is kept for its users.
    EXPECT_EQ(watcher->structure(), nestedStructure());
    EXPECT_EQ(requests.count, 2);
    EXPECT_TRUE(events.empty());
}

} // namespace nx::vms::client::mobile::test
