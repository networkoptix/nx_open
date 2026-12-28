// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMetaEnum>
#include <QtCore/QPointer>

#include <core/resource_management/resource_pool.h>
#include <nx/network/http/http_types.h>
#include <nx/network/socket_global.h>
#include <nx/vms/client/core/cross_system/edge_db_data_loader.h>
#include <nx/vms/client/core/cross_system/edge_db_data_processor.h>
#include <nx/vms/client/core/network/abstract_cloud_status_watcher.h>
#include <nx/vms/client/core/network/edge_db_connection.h>
#include <nx/vms/client/mobile/session/organization_access_watcher.h>
#include <nx/vms/client/mobile/session/organization_session.h>
#include <nx/vms/client/mobile/session/organization_session_manager.h>
#include <nx/vms/client/mobile/session/organization_structure_watcher.h>
#include <nx/vms/client/mobile/test_support/test_context.h>
#include <nx/vms/client/mobile/test_support/test_organization_cloud.h>

namespace nx::vms::client::mobile::test {

namespace {

using namespace std::chrono;

using Status = core::AbstractCloudStatusWatcher::Status;

const nx::Uuid kOrganizationId("6c4b1a5e-0f43-4b8e-9a43-3f7d5e2b9a01");
const nx::Uuid kOtherOrganizationId("7d5c2b6f-1a54-4c9f-8b54-4a8e6f3c0b12");
const QString kSiteId = "1f6e2b9c-7d4a-4c3e-8b5a-9e0d1c2b3a4f";
const QString kOtherSiteId = "2a7f3c0d-8e5b-4d4f-9c6b-0f1e2d3c4b5a";

constexpr auto kAccessCheckPeriod = 10ms;
constexpr auto kStructureUpdatePeriod = 10ms;

/** The edgeDb data and its requests. Outlives the connections, which the sessions destroy. */
struct FakeEdgeDb
{
    /** Devices by Organization id. */
    std::map<nx::Uuid, QJsonArray> devices;

    /** When not set, requests are not sent, like when the Cloud is not online. */
    bool isAvailable = true;

    /** When set, the replies are kept until `replyAll()` is called. */
    bool deferReplies = false;

    /** Number of the loadings which are started, including the ones with not sent requests. */
    int loadingCount = 0;

    /** Time of every started loading since the first one, to check the delays between them. */
    std::vector<milliseconds> loadingTimes;

    int requestCount = 0;
    int canceledRequestCount = 0;
    int connectionCount = 0;

    void addLoading()
    {
        if (!m_timer.isValid())
            m_timer.start();

        ++loadingCount;
        loadingTimes.push_back(milliseconds(m_timer.elapsed()));
    }

    /** Delay between the loading with the given number and the previous one. */
    milliseconds loadingDelay(int number) const
    {
        return loadingTimes[number] - loadingTimes[number - 1];
    }

    void replyAll()
    {
        for (const auto& reply: std::exchange(m_pendingReplies, {}))
            reply();
    }

    void reply(std::function<void()> reply)
    {
        if (deferReplies)
            m_pendingReplies.push_back(std::move(reply));
        else
            reply();
    }

private:
    std::vector<std::function<void()>> m_pendingReplies;
    QElapsedTimer m_timer;
};

class TestEdgeDbConnection: public core::EdgeDbConnection
{
public:
    explicit TestEdgeDbConnection(FakeEdgeDb* edgeDb): m_edgeDb(edgeDb)
    {
        ++m_edgeDb->connectionCount;
    }

    virtual ~TestEdgeDbConnection() override { --m_edgeDb->connectionCount; }

    virtual void cancel(rest::Handle /*handle*/) override { ++m_edgeDb->canceledRequestCount; }

protected:
    /** Answers to the path `/edgeDb/v4/organizations/<id>/<collection>` with a single page. */
    virtual rest::Handle sendGet(const QString& path,
        const nx::network::rest::Params& /*params*/,
        RawCallback callback) override
    {
        // The collection which a loading starts with.
        const QString collection = path.section('/', -1);
        if (collection == "permissions")
            m_edgeDb->addLoading();

        if (!m_edgeDb->isAvailable)
            return 0;

        ++m_edgeDb->requestCount;
        const auto organizationId = nx::Uuid::fromStringSafe(path.section('/', -2, -2));

        QJsonObject body;
        if (collection != "permissions")
        {
            body["results"] =
                collection == "devices" ? m_edgeDb->devices[organizationId] : QJsonArray();
        }

        nx::network::http::Response response;
        response.statusLine.version = nx::network::http::http_1_1;
        response.statusLine.statusCode = nx::network::http::StatusCode::ok;
        response.messageBody = QJsonDocument(body).toJson(QJsonDocument::Compact);

        const auto handle = ++m_lastHandle;
        m_edgeDb->reply([callback = std::move(callback), handle, response = std::move(response)]()
            { callback(handle, SystemError::noError, response); });

        return handle;
    }

private:
    FakeEdgeDb* const m_edgeDb;
    rest::Handle m_lastHandle = 0;
};

/** What the sessions work with instead of the Cloud. Outlives the sessions. */
struct TestEnvironment
{
    FakeEdgeDb edgeDb;
    TestCloudStatusWatcher cloudStatus;
    TestAccessRequests accessRequests;
    TestStructureRequests structureRequests;

    /** Context of the Sites, which share it for simplicity. */
    core::SystemContext* siteContext = nullptr;

    struct LoadRetryDelays
    {
        milliseconds first;
        milliseconds maximum;
    };

    /** For the sessions which are started after it is set. */
    std::optional<LoadRetryDelays> loadRetryDelays;

    /** The watcher of the current or the last session, null when it is destroyed. */
    QPointer<OrganizationAccessWatcher> accessWatcher;

    /** The watcher of the current or the last session, null when it is destroyed. */
    QPointer<OrganizationStructureWatcher> structureWatcher;
};

/** The session without the Cloud. */
class TestOrganizationSession: public OrganizationSession
{
public:
    TestOrganizationSession(
        nx::Uuid organizationId, const QString& organizationName, TestEnvironment* environment):
        OrganizationSession(organizationId, organizationName, &environment->cloudStatus),
        m_environment(environment)
    {
        if (const auto delays = environment->loadRetryDelays)
            setLoadRetryDelays(delays->first, delays->maximum);
    }

protected:
    virtual std::unique_ptr<core::EdgeDbConnection> createConnection() override
    {
        return std::make_unique<TestEdgeDbConnection>(&m_environment->edgeDb);
    }

    virtual std::unique_ptr<core::EdgeDbDataProcessor> createDataProcessor(
        const core::EdgeDbDataLoader* loader) override
    {
        // The processor is used when the session is being destroyed too.
        return std::make_unique<core::EdgeDbDataProcessor>(loader,
            [siteContext = m_environment->siteContext](
                const QString& siteId) -> core::EdgeDbDataProcessor::SiteContext
            {
                if (siteId != kSiteId && siteId != kOtherSiteId)
                    return {};

                return {.systemContext = siteContext};
            });
    }

    virtual std::unique_ptr<OrganizationAccessWatcher> createAccessWatcher() override
    {
        auto result = std::make_unique<TestOrganizationAccessWatcher>(
            organizationId(), &m_environment->accessRequests, kAccessCheckPeriod);
        m_environment->accessWatcher = result.get();
        return result;
    }

    virtual std::unique_ptr<OrganizationStructureWatcher> createStructureWatcher() override
    {
        auto result = std::make_unique<TestOrganizationStructureWatcher>(organizationId(),
            &m_environment->cloudStatus,
            &m_environment->structureRequests,
            kStructureUpdatePeriod);
        m_environment->structureWatcher = result.get();
        return result;
    }

private:
    TestEnvironment* const m_environment;
};

/** The manager of the sessions without the Cloud. */
class TestOrganizationSessionManager: public OrganizationSessionManager
{
public:
    explicit TestOrganizationSessionManager(TestEnvironment* environment):
        OrganizationSessionManager(&environment->cloudStatus),
        m_environment(environment)
    {
    }

protected:
    virtual std::unique_ptr<OrganizationSession> createSession(
        nx::Uuid organizationId, const QString& organizationName) override
    {
        return std::make_unique<TestOrganizationSession>(
            organizationId, organizationName, m_environment);
    }

private:
    TestEnvironment* const m_environment;
};

} // namespace

class OrganizationSessionManagerTest: public ApplicationContextBasedTest
{
public:
    static void SetUpTestSuite()
    {
        // Required by the HTTP client pool, which an edgeDb connection creates.
        s_socketGlobals = std::make_unique<nx::network::SocketGlobals::InitGuard>(
            nx::network::InitializationFlags::disableUdt);
        ApplicationContextBasedTest::SetUpTestSuite();
    }

    static void TearDownTestSuite()
    {
        ApplicationContextBasedTest::TearDownTestSuite();
        s_socketGlobals.reset();
    }

protected:
    OrganizationSessionManagerTest()
    {
        environment.siteContext = systemContext();

        QObject::connect(&manager,
            &OrganizationSessionManager::organizationChanged,
            [this]() { events.push_back("organization " + manager.organizationName()); });
        QObject::connect(&manager,
            &OrganizationSessionManager::sessionEnded,
            [this](OrganizationSessionManager::EndReason reason)
            {
                events.push_back(QString("ended ")
                    + QMetaEnum::fromType<OrganizationSessionManager::EndReason>().valueToKey(
                        int(reason)));
            });
    }

    /** Adds the Device to the edgeDb data of the Organization, returns its id. */
    nx::Uuid givenDevice(
        nx::Uuid organizationId = kOrganizationId, const QString& siteId = kSiteId)
    {
        const auto id = nx::Uuid::createUuid();
        edgeDb.devices[organizationId].append(QJsonObject{
            {"id", id.toSimpleString()},
            {"siteId", siteId},
            {"name", "Camera"},
        });
        return id;
    }

    void givenLoggedIn(nx::Uuid organizationId = kOrganizationId)
    {
        manager.logIn(organizationId, "Organization");
        events.clear();
    }

    /** The access check which is done on the log in is not answered yet. */
    void givenAccessCheckRunning()
    {
        ASSERT_TRUE(waitFor([this]() { return environment.accessRequests.count > 0; }));
    }

    bool hasResource(nx::Uuid id) const
    {
        return !systemContext()->resourcePool()->getResourceById(id).isNull();
    }

    bool waitForResource(nx::Uuid id) const
    {
        return waitFor([this, id]() { return hasResource(id); });
    }

    /** Waits until the ended session has removed its resources and destroyed its parts. */
    bool waitForCleanup() const
    {
        return waitFor([this]() { return edgeDb.connectionCount == 0; });
    }

    bool waitForLoadings(int count) const
    {
        return waitFor([this, count]() { return edgeDb.loadingCount >= count; });
    }

    /** Answers the structure request which the log in makes. */
    void givenStructureAnswered()
    {
        ASSERT_TRUE(waitFor([this]() { return environment.structureRequests.count > 0; }));
        environment.structureRequests.reply(std::nullopt);
    }

    /** The session of the log in gets loaded. */
    void givenLoaded()
    {
        givenStructureAnswered();
        ASSERT_TRUE(waitFor([this]() { return manager.isLoaded(); }));
        events.clear();
    }

    /** Counts the changes of the loaded state, and records them among the events. */
    void watchLoaded()
    {
        QObject::connect(&manager,
            &OrganizationSessionManager::loadedChanged,
            [this]() { events.push_back(manager.isLoaded() ? "loaded" : "not loaded"); });
    }

protected:
    TestEnvironment environment;
    FakeEdgeDb& edgeDb = environment.edgeDb;
    TestOrganizationSessionManager manager{&environment};

    /** Signals of the manager in the order they are emitted. */
    QStringList events;

private:
    static inline std::unique_ptr<nx::network::SocketGlobals::InitGuard> s_socketGlobals;
};

TEST_F(OrganizationSessionManagerTest, sessionIsNotActiveInitially)
{
    EXPECT_FALSE(manager.isActive());
    EXPECT_TRUE(manager.organizationId().isNull());
    EXPECT_TRUE(manager.organizationName().isEmpty());
    EXPECT_EQ(edgeDb.requestCount, 0);
}

TEST_F(OrganizationSessionManagerTest, logInActivatesSession)
{
    manager.logIn(kOrganizationId, "Organization");

    EXPECT_TRUE(manager.isActive());
    EXPECT_EQ(manager.organizationId(), kOrganizationId);
    EXPECT_EQ(manager.organizationName(), "Organization");
    EXPECT_EQ(events, QStringList({"organization Organization"}));
}

TEST_F(OrganizationSessionManagerTest, logInLoadsOrganizationResources)
{
    const auto deviceId = givenDevice();

    manager.logIn(kOrganizationId, "Organization");

    // Permissions, Devices and Layouts are requested.
    EXPECT_EQ(edgeDb.requestCount, 3);
    EXPECT_TRUE(waitForResource(deviceId));
}

TEST_F(OrganizationSessionManagerTest, repeatedLogInToSameOrganizationStartsNewSession)
{
    const auto deviceId = givenDevice();
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));
    const int loadingCount = edgeDb.loadingCount;

    manager.logIn(kOrganizationId, "Renamed organization");

    EXPECT_EQ(manager.organizationName(), "Renamed organization");
    EXPECT_EQ(events,
        QStringList({"organization ", "ended LoggedOut", "organization Renamed organization"}));
    EXPECT_EQ(edgeDb.loadingCount, loadingCount + 1);
    EXPECT_TRUE(waitForResource(deviceId));
}

TEST_F(OrganizationSessionManagerTest, logInToAnotherOrganizationEndsCurrentSession)
{
    const auto deviceId = givenDevice();
    const auto otherDeviceId = givenDevice(kOtherOrganizationId);
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));

    manager.logIn(kOtherOrganizationId, "Other organization");

    EXPECT_TRUE(manager.isActive());
    EXPECT_EQ(manager.organizationId(), kOtherOrganizationId);
    EXPECT_EQ(events,
        QStringList({"organization ", "ended LoggedOut", "organization Other organization"}));

    EXPECT_FALSE(hasResource(deviceId));
    EXPECT_TRUE(waitForResource(otherDeviceId));
    EXPECT_EQ(edgeDb.connectionCount, 1);
}

TEST_F(OrganizationSessionManagerTest, logOutEndsSessionAndRemovesItsResources)
{
    const auto deviceId = givenDevice();
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));

    manager.logOut();

    EXPECT_FALSE(manager.isActive());
    EXPECT_TRUE(manager.organizationId().isNull());
    EXPECT_TRUE(manager.organizationName().isEmpty());
    EXPECT_EQ(events, QStringList({"organization ", "ended LoggedOut"}));

    EXPECT_TRUE(waitForCleanup());
    EXPECT_FALSE(hasResource(deviceId));
    EXPECT_FALSE(environment.accessWatcher);
}

TEST_F(OrganizationSessionManagerTest, resourcesAreRemovedInPortionsAfterLogOut)
{
    const auto deviceId = givenDevice();
    const auto otherSiteDeviceId = givenDevice(kOrganizationId, kOtherSiteId);
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));
    ASSERT_TRUE(waitForResource(otherSiteDeviceId));

    manager.logOut();

    // Logging out does not wait for the resources, which may be a lot.
    EXPECT_TRUE(hasResource(deviceId));
    EXPECT_TRUE(hasResource(otherSiteDeviceId));

    EXPECT_TRUE(waitForCleanup());
    EXPECT_FALSE(hasResource(deviceId));
    EXPECT_FALSE(hasResource(otherSiteDeviceId));
}

TEST_F(OrganizationSessionManagerTest, logInCompletesRemovalOfPreviousSessionResources)
{
    const auto deviceId = givenDevice();
    const auto otherDeviceId = givenDevice(kOtherOrganizationId);
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));
    manager.logOut();

    manager.logIn(kOtherOrganizationId, "Other organization");

    EXPECT_FALSE(hasResource(deviceId));
    EXPECT_EQ(edgeDb.connectionCount, 1);
    EXPECT_TRUE(waitForResource(otherDeviceId));
}

TEST_F(OrganizationSessionManagerTest, repeatedLogInKeepsResourcesOfNewSession)
{
    const auto deviceId = givenDevice();
    const auto otherSiteDeviceId = givenDevice(kOrganizationId, kOtherSiteId);
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(otherSiteDeviceId));
    manager.logOut();

    // The removal of the resources of the ended session is not finished yet.
    manager.logIn(kOrganizationId, "Organization");
    ASSERT_TRUE(waitForResource(deviceId));
    ASSERT_TRUE(waitForResource(otherSiteDeviceId));
    processEvents(/*duration*/ 50ms);

    EXPECT_TRUE(hasResource(deviceId));
    EXPECT_TRUE(hasResource(otherSiteDeviceId));
    EXPECT_EQ(edgeDb.connectionCount, 1);
}

TEST_F(OrganizationSessionManagerTest, logOutStopsLoading)
{
    const auto deviceId = givenDevice();
    edgeDb.deferReplies = true;
    givenLoggedIn();

    manager.logOut();
    EXPECT_EQ(edgeDb.canceledRequestCount, 3);

    // The replies of the canceled requests may still come.
    edgeDb.replyAll();
    processEvents();

    EXPECT_FALSE(hasResource(deviceId));
}

TEST_F(OrganizationSessionManagerTest, logOutWithoutSessionDoesNothing)
{
    manager.logOut();

    EXPECT_FALSE(manager.isActive());
    EXPECT_TRUE(events.empty());
}

TEST_F(OrganizationSessionManagerTest, repeatedLogInAndLogOutLeaveNothing)
{
    const auto deviceId = givenDevice();
    const auto initialResourceCount = systemContext()->resourcePool()->getResources().size();

    for (int i = 0; i < 3; ++i)
    {
        manager.logIn(kOrganizationId, "Organization");
        ASSERT_TRUE(waitForResource(deviceId));
        EXPECT_EQ(edgeDb.connectionCount, 1);

        manager.logOut();
        ASSERT_TRUE(waitForCleanup());
        EXPECT_FALSE(environment.accessWatcher);
        EXPECT_EQ(systemContext()->resourcePool()->getResources().size(), initialResourceCount);
    }
}

TEST_F(OrganizationSessionManagerTest, failedLoadingIsRepeated)
{
    const auto deviceId = givenDevice();
    environment.loadRetryDelays = {.first = 10ms, .maximum = 10ms};
    edgeDb.isAvailable = false;

    manager.logIn(kOrganizationId, "Organization");

    // The session is active without the data, which may be loaded later.
    EXPECT_TRUE(manager.isActive());
    ASSERT_TRUE(waitForLoadings(3));
    EXPECT_FALSE(hasResource(deviceId));
    EXPECT_EQ(edgeDb.requestCount, 0);

    edgeDb.isAvailable = true;

    EXPECT_TRUE(waitForResource(deviceId));
    EXPECT_TRUE(manager.isActive());
}

// The tests of the delays check the measured time only by the bounds which hold on a slow
// machine too: a timer is never early, and the checked upper bounds are several times greater
// than the expected time.

TEST_F(OrganizationSessionManagerTest, failedLoadingIsRepeatedWithGrowingDelay)
{
    environment.loadRetryDelays = {.first = 20ms, .maximum = 10s};
    edgeDb.isAvailable = false;
    givenLoggedIn();

    ASSERT_TRUE(waitForLoadings(4));

    // The timers may be a bit early because of the timestamps rounding.
    EXPECT_GE(edgeDb.loadingDelay(1), 15ms);
    EXPECT_GE(edgeDb.loadingDelay(2), 35ms);
    EXPECT_GE(edgeDb.loadingDelay(3), 75ms);
}

TEST_F(OrganizationSessionManagerTest, loadingRetryDelayIsLimited)
{
    environment.loadRetryDelays = {.first = 10ms, .maximum = 20ms};
    edgeDb.isAvailable = false;
    givenLoggedIn();

    ASSERT_TRUE(waitForLoadings(9));

    // The 9 loadings take about 150 ms. With the unlimited delay it would be 2550 ms at least.
    EXPECT_LT(edgeDb.loadingTimes[8], 1500ms);
}

TEST_F(OrganizationSessionManagerTest, loadingRetryDelayIsResetForNewSession)
{
    environment.loadRetryDelays = {.first = 10ms, .maximum = 10s};
    edgeDb.isAvailable = false;
    givenLoggedIn();
    ASSERT_TRUE(waitForLoadings(7)); //< The next delay is 640 ms.
    manager.logOut();

    givenLoggedIn();
    ASSERT_TRUE(waitForLoadings(9));

    // The first retry of the new session is in 10 ms, not in 640 ms.
    EXPECT_LT(edgeDb.loadingDelay(8), 400ms);
}

TEST_F(OrganizationSessionManagerTest, loadingIsNotRepeatedAfterLogOut)
{
    environment.loadRetryDelays = {.first = 10ms, .maximum = 10ms};
    edgeDb.isAvailable = false;
    givenLoggedIn();

    manager.logOut();
    const int loadingCount = edgeDb.loadingCount;
    processEvents(/*duration*/ 100ms);

    EXPECT_EQ(edgeDb.loadingCount, loadingCount);
}

TEST_F(OrganizationSessionManagerTest, loadingIsPostponedUntilCloudIsOnline)
{
    const auto deviceId = givenDevice();
    environment.loadRetryDelays = {.first = 10ms, .maximum = 10ms};
    environment.cloudStatus.setStatus(Status::Offline);
    edgeDb.isAvailable = false;

    manager.logIn(kOrganizationId, "Organization");
    processEvents(/*duration*/ 100ms);

    // Nothing is repeated, as requests are not sent anyway.
    EXPECT_EQ(edgeDb.loadingCount, 1);
    EXPECT_TRUE(manager.isActive());

    edgeDb.isAvailable = true;
    environment.cloudStatus.setStatus(Status::Online);

    EXPECT_EQ(edgeDb.loadingCount, 2);
    EXPECT_TRUE(waitForResource(deviceId));
}

TEST_F(OrganizationSessionManagerTest, cloudOnlineDoesNotRestartSuccessfulLoading)
{
    const auto deviceId = givenDevice();
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));

    environment.cloudStatus.setStatus(Status::Offline);
    environment.cloudStatus.setStatus(Status::Online);

    EXPECT_EQ(edgeDb.loadingCount, 1);
}

TEST_F(OrganizationSessionManagerTest, accessIsCheckedWhileSessionIsActive)
{
    givenLoggedIn();

    for (int i = 0; i < 2; ++i)
    {
        const int count = environment.accessRequests.count;
        ASSERT_TRUE(waitFor([&]() { return environment.accessRequests.count > count; }));
        environment.accessRequests.reply(/*canLogIn*/ true);
    }

    EXPECT_TRUE(manager.isActive());
    EXPECT_TRUE(events.empty());
}

TEST_F(OrganizationSessionManagerTest, structureWatcherOfSessionIsProvided)
{
    EXPECT_FALSE(manager.structureWatcher());

    givenLoggedIn();

    ASSERT_TRUE(manager.structureWatcher());
    EXPECT_EQ(manager.structureWatcher()->organizationId(), kOrganizationId);
    EXPECT_TRUE(waitFor([this]() { return environment.structureRequests.count > 0; }));
    EXPECT_EQ(environment.structureRequests.organizationIds.back(), kOrganizationId);
}

TEST_F(OrganizationSessionManagerTest, structureWatcherIsReleasedWhenSessionEnds)
{
    givenLoggedIn();
    QPointer<OrganizationStructureWatcher> structureWatcher = manager.structureWatcher();
    QObject::connect(&manager,
        &OrganizationSessionManager::organizationChanged,
        [this]() { events.push_back(manager.structureWatcher() ? "watcher" : "no watcher"); });

    manager.logOut();

    // Its users release it at once. It is kept while the resources are removed, as they may be
    // still in use, and destroyed when the next session starts.
    EXPECT_EQ(events, QStringList({"organization ", "no watcher", "ended LoggedOut"}));
    ASSERT_TRUE(waitForCleanup());
    EXPECT_TRUE(structureWatcher);

    manager.logIn(kOtherOrganizationId, "Other organization");
    EXPECT_FALSE(structureWatcher);
}

TEST_F(OrganizationSessionManagerTest, structureIsNotWatchedAfterLogOut)
{
    givenLoggedIn();
    givenLoaded();
    ASSERT_TRUE(waitFor([this]() { return environment.structureRequests.count > 1; }));

    manager.logOut();
    environment.structureRequests.reply(std::nullopt);
    const int count = environment.structureRequests.count;
    processEvents(/*duration*/ 5 * kStructureUpdatePeriod);

    EXPECT_EQ(environment.structureRequests.count, count);
}

TEST_F(OrganizationSessionManagerTest, structureWatcherFollowsAnotherOrganization)
{
    givenLoggedIn();

    manager.logIn(kOtherOrganizationId, "Other organization");

    ASSERT_TRUE(manager.structureWatcher());
    EXPECT_EQ(manager.structureWatcher()->organizationId(), kOtherOrganizationId);
}

TEST_F(OrganizationSessionManagerTest, sessionIsLoadedWithStructureAndData)
{
    const auto deviceId = givenDevice();
    edgeDb.deferReplies = true;
    watchLoaded();
    givenLoggedIn();

    // Checked when the loading is reported: a bit later the resources are there anyway.
    QObject context;
    std::optional<bool> hasResourceWhenLoaded;
    QObject::connect(&manager,
        &OrganizationSessionManager::loadedChanged,
        &context,
        [&]() { hasResourceWhenLoaded = hasResource(deviceId); });

    givenStructureAnswered();
    processEvents();
    EXPECT_FALSE(manager.isLoaded());

    edgeDb.replyAll();

    // The resources are created by the time the session is loaded.
    ASSERT_TRUE(waitFor([this]() { return manager.isLoaded(); }));
    EXPECT_EQ(hasResourceWhenLoaded, true);
    EXPECT_EQ(events, QStringList{"loaded"});
}

TEST_F(OrganizationSessionManagerTest, sessionIsNotLoadedUntilStructureIsAnswered)
{
    watchLoaded();
    givenLoggedIn();

    processEvents(/*duration*/ 5 * kStructureUpdatePeriod);

    EXPECT_FALSE(manager.isLoaded());
    EXPECT_TRUE(events.empty());
}

TEST_F(OrganizationSessionManagerTest, sessionIsLoadedWhenCloudIsOffline)
{
    environment.cloudStatus.setStatus(Status::Offline);
    edgeDb.isAvailable = false;
    givenLoggedIn();

    // Nothing is received, and nothing is to be shown until the Cloud is online.
    givenStructureAnswered();

    EXPECT_TRUE(waitFor([this]() { return manager.isLoaded(); }));
}

TEST_F(OrganizationSessionManagerTest, endedSessionIsNotLoaded)
{
    watchLoaded();
    givenLoggedIn();
    givenLoaded();

    manager.logOut();

    EXPECT_FALSE(manager.isLoaded());
    EXPECT_EQ(events, QStringList({"organization ", "not loaded", "ended LoggedOut"}));
}

TEST_F(OrganizationSessionManagerTest, newSessionIsNotLoaded)
{
    givenLoggedIn();
    givenLoaded();

    manager.logIn(kOtherOrganizationId, "Other organization");

    EXPECT_FALSE(manager.isLoaded());
}

TEST_F(OrganizationSessionManagerTest, deniedAccessEndsSession)
{
    const auto deviceId = givenDevice();
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));
    givenAccessCheckRunning();

    // E.g. the Organization is removed or the User permissions are revoked.
    environment.accessRequests.reply(/*canLogIn*/ false);

    // The reason is reported after the session is ended.
    EXPECT_FALSE(manager.isActive());
    EXPECT_EQ(events, QStringList({"organization ", "ended AccessLost"}));

    EXPECT_TRUE(waitForCleanup());
    EXPECT_FALSE(hasResource(deviceId));
}

TEST_F(OrganizationSessionManagerTest, cloudLogOutEndsSession)
{
    const auto deviceId = givenDevice();
    givenLoggedIn();
    ASSERT_TRUE(waitForResource(deviceId));

    environment.cloudStatus.setStatus(Status::LoggedOut);

    // Ended at once, the handlers of the log out which follow expect it. Not an access loss.
    EXPECT_FALSE(manager.isActive());
    EXPECT_EQ(events, QStringList({"organization ", "ended CloudLoggedOut"}));

    EXPECT_TRUE(waitForCleanup());
    EXPECT_FALSE(hasResource(deviceId));
}

TEST_F(OrganizationSessionManagerTest, logInIsRejectedAfterCloudLogOut)
{
    environment.cloudStatus.setStatus(Status::LoggedOut);

    // E.g. an Organization tile is tapped before the Organizations are cleared.
    EXPECT_FALSE(manager.logIn(kOrganizationId, "Organization"));

    EXPECT_FALSE(manager.isActive());
    EXPECT_TRUE(events.empty());
    EXPECT_EQ(edgeDb.loadingCount, 0);
}

TEST_F(OrganizationSessionManagerTest, accessLossIsNotReportedAfterLogOut)
{
    givenLoggedIn();
    givenAccessCheckRunning();
    manager.logOut();
    events.clear();

    environment.accessRequests.reply(/*canLogIn*/ false);
    environment.cloudStatus.setStatus(Status::LoggedOut);
    processEvents();

    EXPECT_TRUE(events.empty());
}

TEST_F(OrganizationSessionManagerTest, sessionCanBeStartedAgainAfterAccessLoss)
{
    const auto deviceId = givenDevice();
    givenLoggedIn();
    givenAccessCheckRunning();
    environment.accessRequests.reply(/*canLogIn*/ false);

    givenLoggedIn();
    processEvents();

    EXPECT_TRUE(manager.isActive());
    EXPECT_TRUE(environment.accessWatcher);
    EXPECT_TRUE(waitForResource(deviceId));
    EXPECT_TRUE(events.empty());
}

TEST_F(OrganizationSessionManagerTest, destroyedSessionRemovesItsResources)
{
    const auto deviceId = givenDevice();
    {
        TestOrganizationSessionManager temporaryManager(&environment);
        temporaryManager.logIn(kOrganizationId, "Organization");
        ASSERT_TRUE(waitForResource(deviceId));
    }

    EXPECT_FALSE(hasResource(deviceId));
    EXPECT_EQ(edgeDb.connectionCount, 0);
}

} // namespace nx::vms::client::mobile::test
