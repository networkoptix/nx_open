// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <optional>

#include <gtest/gtest.h>

#include <QtCore/QMap>
#include <QtCore/QStringList>

#include <core/resource/camera_resource.h>
#include <core/resource/media_server_resource.h>
#include <core/resource_management/resource_pool.h>
#include <nx/vms/client/core/client_core_globals.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/unique_key_source.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/models/organization_tree_model.h>
#include <nx/vms/client/mobile/resource_views/entity_resource_tree/organization_tree_entity_builder.h>
#include <nx/vms/client/mobile/session/organization_structure_watcher.h>
#include <nx/vms/client/mobile/test_support/test_context.h>
#include <nx/vms/client/mobile/test_support/test_organization_cloud.h>

namespace nx::vms::client::mobile::test {

namespace {

using namespace std::chrono;

using Structure = OrganizationStructureWatcher::Structure;

const nx::Uuid kOrganizationId("6c4b1a5e-0f43-4b8e-9a43-3f7d5e2b9a01");
const nx::Uuid kOtherOrganizationId("7d5c2b6f-1a54-4c9f-8b54-4a8e6f3c0b12");
const nx::Uuid kFolderId("1a2b3c4d-0000-4000-8000-000000000001");
const QString kSiteId = "5e6f7a8b-0000-4000-8000-000000000001";
const QString kOtherSiteId = "5e6f7a8b-0000-4000-8000-000000000002";

/** The Sites have no names without the Cloud, so the tests show them by these labels. */
const QMap<QString, QString> kSiteLabels{
    {kSiteId, "Site"},
    {kOtherSiteId, "Other site"},
};

constexpr auto kStructureUpdatePeriod = 10ms;

/** The Folder with the Site, and the Other site at the top level. */
Structure siteInFolder()
{
    return {
        .folders = {{kFolderId, {.name = "Folder"}}},
        .siteFolderPaths = {{kSiteId, {kFolderId}}},
    };
}

using SiteContexts = std::map<QString, std::unique_ptr<core::SystemContext>>;

/** Shows the Sites of the test, with the resources of those which have a context. */
class TestOrganizationTreeModel: public OrganizationTreeModel
{
public:
    explicit TestOrganizationTreeModel(const SiteContexts* siteContexts):
        OrganizationTreeModel(
            std::make_unique<entity_resource_tree::OrganizationTreeEntityBuilder>(
                [siteContexts](const QString& siteId) -> core::SystemContext*
                {
                    const auto context = siteContexts->find(siteId);
                    return context != siteContexts->end() ? context->second.get() : nullptr;
                }),
            [](nx::Uuid /*organizationId*/)
            {
                auto source = std::make_shared<core::entity_item_model::UniqueStringSource>();
                source->initializeRequest = [source = source.get()]()
                {
                    source->setKeysHandler(kSiteLabels.keys());
                };
                return source;
            })
    {
    }
};

} // namespace

/**
 * The Sites come from the Cloud, which does not exist in the unit tests, so the test provides
 * them. The tree of a Site is checked by `OrganizationTreeEntityBuilderTest`.
 */
class OrganizationTreeModelTest: public ApplicationContextBasedTest
{
protected:
    OrganizationTreeModelTest()
    {
        QObject::connect(&model,
            &OrganizationTreeModel::structureWatcherChanged,
            [this]() { events.push_back("structureWatcher"); });
        QObject::connect(&model,
            &BaseResourceTreeModel::rootEntityUpdated,
            [this]() { events.push_back("tree"); });
    }

    std::unique_ptr<OrganizationStructureWatcher> createStructureWatcher(
        nx::Uuid organizationId = kOrganizationId)
    {
        return std::make_unique<TestOrganizationStructureWatcher>(
            organizationId, &cloudStatus, &structureRequests, kStructureUpdatePeriod);
    }

    void givenStructureWatcherSet()
    {
        model.setStructureWatcher(structureWatcher.get());
        events.clear();
    }

    /** Waits for the next request of the structure and answers it. */
    void givenStructure(const std::optional<Structure>& value = Structure())
    {
        const int count = structureRequests.count;
        ASSERT_TRUE(waitFor([this, count]() { return structureRequests.count > count; }));
        structureRequests.reply(value);
    }

    /** Labels of the Sites, names of the Folders; the Sites have no order without names. */
    QStringList sortedLabels(const QModelIndex& parent = {}) const
    {
        QStringList result;
        for (int row = 0; row < model.rowCount(parent); ++row)
        {
            const auto index = model.index(row, 0, parent);
            const auto siteId = index.data(core::SiteIdRole).toString();
            result.push_back(
                siteId.isEmpty() ? index.data().toString() : kSiteLabels.value(siteId));
        }

        std::ranges::sort(result);
        return result;
    }

    /** The Folder is at the top level, and the Site in it is not. */
    QModelIndex folderIndex() const
    {
        const auto indexes = model.match(model.index(0, 0),
            core::OrganizationFolderIdRole,
            kFolderId.toSimpleString(),
            /*hits*/ 1,
            Qt::MatchExactly);
        return indexes.empty() ? QModelIndex() : indexes.first();
    }

    /** Adds the camera to the context of the Site, which is created with its first camera. */
    QnVirtualCameraResourcePtr givenCamera(const QString& siteId, const nx::Uuid& cameraId)
    {
        auto& context = siteContexts[siteId];
        if (!context)
        {
            context.reset(appContext()->createSystemContext(core::SystemContext::Mode::unitTests));
            context->resourcePool()->addResource(createServer());
        }

        const auto camera = createCamera();
        camera->setIdUnsafe(cameraId);
        camera->setParentId(context->resourcePool()->servers().first()->getId());
        context->resourcePool()->addResource(camera);
        return camera;
    }

protected:
    TestCloudStatusWatcher cloudStatus;
    TestStructureRequests structureRequests;
    std::unique_ptr<OrganizationStructureWatcher> structureWatcher = createStructureWatcher();

    /** Signals of the model in the order they are emitted. Outlives the model, which emits too. */
    QStringList events;

    /** The Sites which are not here have no resources. Outlive the model, which shows them. */
    SiteContexts siteContexts;

    TestOrganizationTreeModel model{&siteContexts};
};

TEST_F(OrganizationTreeModelTest, modelWithoutStructureWatcherIsEmpty)
{
    EXPECT_EQ(model.structureWatcher(), nullptr);
    EXPECT_EQ(model.rowCount(), 0);
}

TEST_F(OrganizationTreeModelTest, treeIsNotBuiltUntilStructureIsLoaded)
{
    givenStructureWatcherSet();
    processEvents(5 * kStructureUpdatePeriod);

    ASSERT_EQ(structureRequests.count, 1);
    EXPECT_EQ(model.rowCount(), 0);

    structureRequests.reply(siteInFolder());

    // The Sites are placed in their Folders at once.
    EXPECT_EQ(events, QStringList{"tree"});
    EXPECT_EQ(sortedLabels(), QStringList({"Folder", "Other site"}));
    EXPECT_EQ(sortedLabels(folderIndex()), QStringList{"Site"});
}

TEST_F(OrganizationTreeModelTest, treeIsBuiltWhenStructureIsNotKnown)
{
    givenStructureWatcherSet();

    // E.g. the Cloud is offline: the Sites are shown without Folders.
    givenStructure(std::nullopt);

    EXPECT_EQ(events, QStringList{"tree"});
    EXPECT_EQ(sortedLabels(), QStringList({"Other site", "Site"}));
}

TEST_F(OrganizationTreeModelTest, treeIsRebuiltOnceStructureIsKnown)
{
    givenStructureWatcherSet();
    givenStructure(std::nullopt);
    events.clear();

    // The Sites are placed in their Folders at once, not moved there one by one. The Sites of the
    // previous tree, which handle the same change, are destroyed meanwhile.
    givenStructure(siteInFolder());
    EXPECT_EQ(events, QStringList{"tree"});
    EXPECT_EQ(sortedLabels(), QStringList({"Folder", "Other site"}));
    events.clear();

    // The tree places the Sites anew by itself since then.
    givenStructure(Structure());
    EXPECT_TRUE(events.empty());
    EXPECT_EQ(sortedLabels(), QStringList({"Other site", "Site"}));
}

TEST_F(OrganizationTreeModelTest, loadedStructureIsShownAtOnce)
{
    givenStructure(siteInFolder());

    model.setStructureWatcher(structureWatcher.get());

    EXPECT_EQ(events, QStringList({"tree", "structureWatcher"}));
    EXPECT_EQ(sortedLabels(), QStringList({"Folder", "Other site"}));
}

TEST_F(OrganizationTreeModelTest, changedStructureDoesNotRebuildTree)
{
    givenStructureWatcherSet();
    givenStructure();
    events.clear();

    // The tree places the Sites anew by itself.
    givenStructure(siteInFolder());

    EXPECT_TRUE(events.empty());
    EXPECT_EQ(sortedLabels(), QStringList({"Folder", "Other site"}));
}

TEST_F(OrganizationTreeModelTest, treeIsRebuiltForAnotherStructureWatcher)
{
    givenStructureWatcherSet();
    givenStructure();
    const auto otherStructureWatcher = createStructureWatcher(kOtherOrganizationId);
    events.clear();

    // The next session is started: its tree is built once its structure is loaded.
    model.setStructureWatcher(otherStructureWatcher.get());
    EXPECT_EQ(model.structureWatcher(), otherStructureWatcher.get());
    EXPECT_EQ(events, QStringList({"tree", "structureWatcher"}));
    EXPECT_EQ(model.rowCount(), 0);
    events.clear();

    // The previous watcher requests periodically too.
    const auto isRequested = [this]()
    {
        return std::ranges::count(structureRequests.organizationIds, kOtherOrganizationId) > 0;
    };
    ASSERT_TRUE(waitFor(isRequested));
    structureRequests.reply(siteInFolder());
    EXPECT_EQ(events, QStringList{"tree"});
    EXPECT_EQ(sortedLabels(), QStringList({"Folder", "Other site"}));
}

TEST_F(OrganizationTreeModelTest, treeIsClearedWithoutStructureWatcher)
{
    givenStructureWatcherSet();
    givenStructure();
    ASSERT_EQ(model.rowCount(), 2);
    events.clear();

    // The session is ended.
    model.setStructureWatcher(nullptr);

    EXPECT_EQ(events, QStringList({"tree", "structureWatcher"}));
    EXPECT_EQ(model.rowCount(), 0);
}

TEST_F(OrganizationTreeModelTest, treeIsClearedWhenStructureWatcherIsDestroyed)
{
    givenStructureWatcherSet();
    givenStructure();
    ASSERT_EQ(model.rowCount(), 2);
    events.clear();

    // E.g. the session is destroyed before the model at the exit.
    structureWatcher.reset();

    EXPECT_EQ(model.structureWatcher(), nullptr);
    EXPECT_EQ(events, QStringList({"tree", "structureWatcher"}));
    EXPECT_EQ(model.rowCount(), 0);
}

TEST_F(OrganizationTreeModelTest, resourceIsFoundOnItsSite)
{
    // The same camera on two Sites has the same id, which is derived from its physical id.
    const auto cameraId = nx::Uuid::createUuid();
    const auto siteCamera = givenCamera(kSiteId, cameraId);
    const auto otherSiteCamera = givenCamera(kOtherSiteId, cameraId);
    givenStructureWatcherSet();
    givenStructure();

    // The Sites have no order, so each camera is looked for.
    for (const auto& camera: {siteCamera, otherSiteCamera})
    {
        const auto index = model.resourceIndex(camera.get());
        EXPECT_EQ(index.data(core::ResourceRole).value<QnResourcePtr>().get(), camera.get());
    }
}

TEST_F(OrganizationTreeModelTest, replacedStructureIsNotFollowed)
{
    givenStructureWatcherSet();
    const auto otherStructureWatcher = createStructureWatcher(kOtherOrganizationId);
    model.setStructureWatcher(otherStructureWatcher.get());
    events.clear();

    // The previous watcher does not matter anymore.
    structureWatcher.reset();

    EXPECT_EQ(model.structureWatcher(), otherStructureWatcher.get());
    EXPECT_TRUE(events.empty());
}

} // namespace nx::vms::client::mobile::test
