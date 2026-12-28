// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QStringList>

#include <core/resource/camera_resource.h>
#include <core/resource/media_server_resource.h>
#include <core/resource_management/resource_pool.h>
#include <nx/vms/client/core/client_core_globals.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/unique_key_source.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity_item_model.h>
#include <nx/vms/client/core/skin/resource_icon_cache.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/client/core/test_utils/resource_tree_model_index_condition.h>
#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/resource_views/entity_resource_tree/organization_tree_entity_builder.h>
#include <nx/vms/client/mobile/session/organization_structure_watcher.h>
#include <nx/vms/client/mobile/test_support/test_context.h>
#include <nx/vms/client/mobile/test_support/test_organization_cloud.h>
#include <nx/vms/common/test_support/model/item_model_test_helper.h>

namespace nx::vms::client::mobile::test {

namespace {

using namespace std::chrono;
using namespace nx::vms::client::core::test::index_condition;

using Builder = entity_resource_tree::OrganizationTreeEntityBuilder;
using FolderPath = OrganizationStructureWatcher::FolderPath;
using NodeType = core::ResourceTree::NodeType;
using ResourceIconCache = core::ResourceIconCache;
using Structure = OrganizationStructureWatcher::Structure;

const nx::Uuid kOrganizationId("6c4b1a5e-0f43-4b8e-9a43-3f7d5e2b9a01");
const nx::Uuid kFolderId("1a2b3c4d-0000-4000-8000-000000000001");
const nx::Uuid kSubfolderId("1a2b3c4d-0000-4000-8000-000000000002");
const nx::Uuid kOtherFolderId("1a2b3c4d-0000-4000-8000-000000000003");
const QString kSiteId = "5e6f7a8b-0000-4000-8000-000000000001";
const QString kOtherSiteId = "5e6f7a8b-0000-4000-8000-000000000002";
const QString kThirdSiteId = "5e6f7a8b-0000-4000-8000-000000000003";

/** The Sites have no names without the Cloud, so the tests show them by these labels. */
const QMap<QString, QString> kSiteLabels{
    {kSiteId, "Site"},
    {kOtherSiteId, "Other site"},
    {kThirdSiteId, "Third site"},
};

constexpr auto kStructureUpdatePeriod = 10ms;

/** Condition of the node with the given name and type. */
Condition node(const QString& name, NodeType nodeType)
{
    return allOf(displayFullMatch(name), nodeTypeDataMatch(nodeType));
}

Condition folderNode(const QString& name)
{
    return node(name, NodeType::organizationFolder);
}

Condition siteNode(const QString& siteId)
{
    return allOf(nodeTypeDataMatch(NodeType::cloudSystem), dataMatch(core::SiteIdRole, siteId));
}

/** The label of a Site, the name of another node. */
QString label(const QModelIndex& index)
{
    const auto siteId = index.data(core::SiteIdRole).toString();
    return siteId.isEmpty() ? index.data().toString() : kSiteLabels.value(siteId, siteId);
}

/** For the Sites, which have no names to be sorted by. */
std::vector<QString> sorted(std::vector<QString> labels)
{
    std::ranges::sort(labels);
    return labels;
}

/** Both Sites of the test at the top level. */
Structure topLevelSites()
{
    return {
        .siteFolderPaths =
            {
                {kSiteId, {}},
                {kOtherSiteId, {}},
            },
    };
}

/** The Folder with the Site, and the Other site at the top level. */
Structure siteInFolder()
{
    return {
        .folders = {{kFolderId, {.name = "Folder"}}},
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId}},
                {kOtherSiteId, {}},
            },
    };
}

} // namespace

class OrganizationTreeEntityBuilderTest:
    public ApplicationContextBasedTest,
    public nx::vms::common::test::ItemModelTestHelper
{
protected:
    virtual void SetUp() override
    {
        ApplicationContextBasedTest::SetUp();

        // The Sites share the context of the test, so they have the same resources.
        builder = std::make_unique<Builder>(
            [this](const QString& siteId) -> core::SystemContext*
            {
                if (sitesWithoutContext.contains(siteId))
                    return nullptr;

                return siteContexts.value(siteId, systemContext());
            });

        treeModel = std::make_unique<core::entity_item_model::EntityItemModel>();

        structureWatcher = std::make_unique<TestOrganizationStructureWatcher>(
            kOrganizationId, &cloudStatus, &structureRequests, kStructureUpdatePeriod);
    }

    virtual void TearDown() override
    {
        treeModel->setRootEntity(nullptr);
        rootEntity.reset();
        treeModel.reset();
        builder.reset();
        structureWatcher.reset();
        ApplicationContextBasedTest::TearDown();
    }

    virtual QAbstractItemModel* model() const override { return treeModel.get(); }

    /** Answers the first request of the structure and shows the tree of the Organization. */
    void givenOrganizationShown(const std::optional<Structure>& value = topLevelSites())
    {
        givenStructure(value);

        auto source = std::make_shared<core::entity_item_model::UniqueStringSource>();
        source->initializeRequest = [this, source = source.get()]()
        {
            source->setKeysHandler(QVector<QString>(sourceSiteIds.begin(), sourceSiteIds.end()));
        };
        sitesSource = source;

        rootEntity = builder->createRootTreeEntity(structureWatcher.get(), source);
        treeModel->setRootEntity(rootEntity.get());
    }

    /** Waits for the next request of the structure and answers it. */
    void givenStructure(const std::optional<Structure>& value)
    {
        const int count = structureRequests.count;
        ASSERT_TRUE(waitFor([this, count]() { return structureRequests.count > count; }));
        structureRequests.reply(value);
    }

    void addSite(const QString& siteId)
    {
        sourceSiteIds.append(siteId);
        (*sitesSource.lock()->addKeyHandler)(siteId);
    }

    void removeSite(const QString& siteId)
    {
        sourceSiteIds.removeAll(siteId);
        (*sitesSource.lock()->removeKeyHandler)(siteId);
    }

    auto givenCamera()
    {
        const auto server = addServer("server");
        return addCamera("camera", server->getId());
    }

    /** A context of the Site, which has only its own camera. */
    std::unique_ptr<core::SystemContext> givenSiteContext(
        const QString& siteId, const QString& cameraName)
    {
        std::unique_ptr<core::SystemContext> context(
            appContext()->createSystemContext(core::SystemContext::Mode::unitTests));

        const auto server = createServer();
        context->resourcePool()->addResource(server);

        const auto camera = createCamera();
        camera->setIdUnsafe(nx::Uuid::createUuid());
        camera->setName(cameraName);
        camera->setParentId(server->getId());
        context->resourcePool()->addResource(camera);

        siteContexts.insert(siteId, context.get());
        return context;
    }

    std::vector<QString> labels(const Condition& condition) const
    {
        std::vector<QString> result;
        for (const auto& index: allMatchingIndexes(condition))
            result.push_back(label(index));
        return result;
    }

    std::vector<QString> topLevelLabels() const { return labels(topLevelNode()); }

    std::vector<QString> childLabels(const Condition& parent) const
    {
        return labels(directChildOf(parent));
    }

    std::vector<QString> cameraNames(const QString& siteId) const
    {
        return childLabels(
            allOf(directChildOf(siteNode(siteId)), node("Cameras", NodeType::camerasAndDevices)));
    }

protected:
    TestCloudStatusWatcher cloudStatus;
    TestStructureRequests structureRequests;
    std::unique_ptr<OrganizationStructureWatcher> structureWatcher;

    /** Sites which the source of the tree provides. */
    QStringList sourceSiteIds{kSiteId, kOtherSiteId};
    std::weak_ptr<core::entity_item_model::UniqueStringSource> sitesSource;

    QSet<QString> sitesWithoutContext;

    /** The Sites which are not here use the context of the test. */
    QMap<QString, core::SystemContext*> siteContexts;

    std::unique_ptr<Builder> builder;
    std::unique_ptr<core::entity_item_model::EntityItemModel> treeModel;
    core::entity_item_model::AbstractEntityPtr rootEntity;
};

// ------------------------------------------------------------------------------------------------
// Sites and Folders.

TEST_F(OrganizationTreeEntityBuilderTest, sitesWithoutFoldersAreShownAtTopLevel)
{
    givenOrganizationShown();

    EXPECT_EQ(sorted(topLevelLabels()), (std::vector<QString>{"Other site", "Site"}));
    EXPECT_TRUE(onlyOneMatches(allOf(topLevelNode(), siteNode(kSiteId))));
}

TEST_F(OrganizationTreeEntityBuilderTest, siteIsNotOpenable)
{
    givenOrganizationShown();

    const auto site = uniqueMatchingIndex(siteNode(kSiteId));

    // It has no resource to open, only its contents to expand.
    EXPECT_FALSE(site.data(core::ResourceRole).isValid());
    EXPECT_TRUE(iconFullMatch(ResourceIconCache::OtherSystem)(site));
}

TEST_F(OrganizationTreeEntityBuilderTest, siteOutsideOfStructureIsShownAtTopLevel)
{
    // E.g. the Site is added to the Organization after the structure is received.
    sourceSiteIds.append(kThirdSiteId);
    givenOrganizationShown();

    EXPECT_TRUE(onlyOneMatches(allOf(topLevelNode(), siteNode(kThirdSiteId))));
}

TEST_F(OrganizationTreeEntityBuilderTest, sitesArePlacedInTheirFolders)
{
    givenOrganizationShown(Structure{
        .folders =
            {
                {kFolderId, {.name = "Folder"}},
                {kSubfolderId, {.name = "Subfolder"}},
            },
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId, kSubfolderId}},
                {kOtherSiteId, {}},
            },
    });

    EXPECT_EQ(topLevelLabels(), (std::vector<QString>{"Folder", "Other site"}));
    EXPECT_EQ(childLabels(folderNode("Folder")), std::vector<QString>{"Subfolder"});
    EXPECT_EQ(childLabels(folderNode("Subfolder")), std::vector<QString>{"Site"});
}

TEST_F(OrganizationTreeEntityBuilderTest, folderIdsAreProvided)
{
    givenOrganizationShown(Structure{
        .folders =
            {
                {kFolderId, {.name = "Folder"}},
                {kSubfolderId, {.name = "Subfolder"}},
            },
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId, kSubfolderId}},
                {kOtherSiteId, {}},
            },
    });

    const auto folder = uniqueMatchingIndex(folderNode("Folder"));
    EXPECT_EQ(folder.data(core::OrganizationFolderIdRole).toString(), kFolderId.toSimpleString());
    EXPECT_FALSE(folder.data(core::ResourceRole).isValid());

    EXPECT_EQ(uniqueMatchingIndex(folderNode("Subfolder")).data(core::OrganizationFolderIdRole),
        kSubfolderId.toSimpleString());
    EXPECT_EQ(uniqueMatchingIndex(siteNode(kSiteId)).data(core::OrganizationFolderIdRole),
        kSubfolderId.toSimpleString());
    EXPECT_EQ(uniqueMatchingIndex(siteNode(kOtherSiteId)).data(core::OrganizationFolderIdRole),
        QString());
}

TEST_F(OrganizationTreeEntityBuilderTest, foldersAreShownBeforeSites)
{
    givenOrganizationShown(Structure{
        .folders = {{kFolderId, {.name = "Z folder"}}},
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId}},
                {kOtherSiteId, {}},
            },
    });

    EXPECT_EQ(topLevelLabels(), (std::vector<QString>{"Z folder", "Other site"}));
}

TEST_F(OrganizationTreeEntityBuilderTest, foldersAreSortedNaturally)
{
    sourceSiteIds.append(kThirdSiteId);
    givenOrganizationShown(Structure{
        .folders =
            {
                {kFolderId, {.name = "Folder 10"}},
                {kSubfolderId, {.name = "Folder 2"}},
                {kOtherFolderId, {.name = "folder 1"}},
            },
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId}},
                {kOtherSiteId, {kSubfolderId}},
                {kThirdSiteId, {kOtherFolderId}},
            },
    });

    EXPECT_EQ(topLevelLabels(), (std::vector<QString>{"folder 1", "Folder 2", "Folder 10"}));
}

TEST_F(OrganizationTreeEntityBuilderTest, foldersWithoutSitesAreNotShown)
{
    givenOrganizationShown(Structure{
        .folders =
            {
                {kFolderId, {.name = "Folder"}},
                {kSubfolderId, {.name = "Empty subfolder"}},
                {kOtherFolderId, {.name = "Empty folder"}},
            },
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId}},
                {kOtherSiteId, {}},
            },
    });

    EXPECT_EQ(topLevelLabels(), (std::vector<QString>{"Folder", "Other site"}));
    EXPECT_EQ(childLabels(folderNode("Folder")), std::vector<QString>{"Site"});
}

TEST_F(OrganizationTreeEntityBuilderTest, foldersDeeperThanLimitAreNotShown)
{
    Structure value = topLevelSites();
    FolderPath path;
    for (int depth = 0; depth <= Builder::kMaxFolderDepth; ++depth)
    {
        const auto id = nx::Uuid::createUuid();
        value.folders.emplace(
            id, OrganizationStructureWatcher::Folder{.name = QString("Folder %1").arg(depth)});
        path.push_back(id);
    }
    value.siteFolderPaths.at(kSiteId) = path;

    givenOrganizationShown(value);

    // The Site is shown in its deepest ancestor which is shown.
    const auto deepestShownName = QString("Folder %1").arg(Builder::kMaxFolderDepth - 1);
    EXPECT_EQ(childLabels(folderNode(deepestShownName)), std::vector<QString>{"Site"});
    EXPECT_TRUE(noneMatches(folderNode(QString("Folder %1").arg(Builder::kMaxFolderDepth))));
}

TEST_F(OrganizationTreeEntityBuilderTest, siteIsMovedToAnotherFolder)
{
    auto inFolder = siteInFolder();
    inFolder.folders.emplace(
        kOtherFolderId, OrganizationStructureWatcher::Folder{.name = "Other folder"});
    givenOrganizationShown(inFolder);

    auto inOtherFolder = inFolder;
    inOtherFolder.siteFolderPaths.at(kSiteId) = {kOtherFolderId};
    givenStructure(inOtherFolder);

    // The Folder without Sites is removed.
    EXPECT_EQ(topLevelLabels(), (std::vector<QString>{"Other folder", "Other site"}));
    EXPECT_EQ(childLabels(folderNode("Other folder")), std::vector<QString>{"Site"});
}

TEST_F(OrganizationTreeEntityBuilderTest, siteIsMovedToTopLevel)
{
    givenOrganizationShown(siteInFolder());
    ASSERT_EQ(topLevelLabels(), (std::vector<QString>{"Folder", "Other site"}));

    auto atTopLevel = siteInFolder();
    atTopLevel.siteFolderPaths.at(kSiteId) = {};
    givenStructure(atTopLevel);

    EXPECT_EQ(sorted(topLevelLabels()), (std::vector<QString>{"Other site", "Site"}));
}

TEST_F(OrganizationTreeEntityBuilderTest, sitesAreMovedWithTheirFolder)
{
    givenOrganizationShown(Structure{
        .folders =
            {
                {kFolderId, {.name = "Folder"}},
                {kSubfolderId, {.name = "Subfolder"}},
            },
        .siteFolderPaths =
            {
                {kSiteId, {kSubfolderId}},
                {kOtherSiteId, {kFolderId}},
            },
    });

    // The Folder of the Site is the same, only its path is changed.
    givenStructure(Structure{
        .folders =
            {
                {kFolderId, {.name = "Folder"}},
                {kSubfolderId, {.name = "Subfolder"}},
            },
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId, kSubfolderId}},
                {kOtherSiteId, {kFolderId}},
            },
    });

    EXPECT_EQ(topLevelLabels(), std::vector<QString>{"Folder"});
    EXPECT_EQ(
        childLabels(folderNode("Folder")), (std::vector<QString>{"Subfolder", "Other site"}));
    EXPECT_EQ(childLabels(folderNode("Subfolder")), std::vector<QString>{"Site"});
}

TEST_F(OrganizationTreeEntityBuilderTest, renamedFolderIsSortedAgain)
{
    const Structure value{
        .folders =
            {
                {kFolderId, {.name = "A folder"}},
                {kOtherFolderId, {.name = "B folder"}},
            },
        .siteFolderPaths =
            {
                {kSiteId, {kFolderId}},
                {kOtherSiteId, {kOtherFolderId}},
            },
    };
    givenOrganizationShown(value);

    auto renamed = value;
    renamed.folders.at(kFolderId).name = "C folder";
    givenStructure(renamed);

    EXPECT_EQ(topLevelLabels(), (std::vector<QString>{"B folder", "C folder"}));
}

TEST_F(OrganizationTreeEntityBuilderTest, sitesArePlacedInFoldersOnceStructureIsKnown)
{
    // E.g. the Cloud is offline at the first request.
    givenOrganizationShown(std::nullopt);
    ASSERT_EQ(sorted(topLevelLabels()), (std::vector<QString>{"Other site", "Site"}));

    givenStructure(siteInFolder());

    EXPECT_EQ(topLevelLabels(), (std::vector<QString>{"Folder", "Other site"}));
}

TEST_F(OrganizationTreeEntityBuilderTest, addedSiteIsPlacedInItsFolder)
{
    auto value = topLevelSites();
    value.folders.emplace(kFolderId, OrganizationStructureWatcher::Folder{.name = "Folder"});
    value.siteFolderPaths.emplace(kThirdSiteId, FolderPath{kFolderId});
    givenOrganizationShown(value);
    ASSERT_TRUE(noneMatches(folderNode("Folder")));

    addSite(kThirdSiteId);

    EXPECT_EQ(childLabels(folderNode("Folder")), std::vector<QString>{"Third site"});
}

TEST_F(OrganizationTreeEntityBuilderTest, folderOfRemovedSiteIsRemoved)
{
    givenOrganizationShown(siteInFolder());

    removeSite(kSiteId);

    EXPECT_EQ(topLevelLabels(), std::vector<QString>{"Other site"});
}

// ------------------------------------------------------------------------------------------------
// Resources of a Site.

TEST_F(OrganizationTreeEntityBuilderTest, siteWithoutResourcesHasNoChildren)
{
    givenOrganizationShown();

    EXPECT_TRUE(hasNoChildren()(uniqueMatchingIndex(siteNode(kSiteId))));
}

TEST_F(OrganizationTreeEntityBuilderTest, layoutsAreShownBeforeCameras)
{
    givenOrganizationShown();
    givenCamera();
    addLayout("layout");

    EXPECT_EQ(childLabels(siteNode(kSiteId)), (std::vector<QString>{"Layouts", "Cameras"}));

    // The Sites of the test share the resources, so the nodes of one of them are checked.
    const auto ofSite = directChildOf(siteNode(kSiteId));
    EXPECT_EQ(childLabels(allOf(ofSite, node("Cameras", NodeType::camerasAndDevices))),
        std::vector<QString>{"camera"});
    EXPECT_EQ(childLabels(allOf(ofSite, node("Layouts", NodeType::layouts))),
        std::vector<QString>{"layout"});
}

TEST_F(OrganizationTreeEntityBuilderTest, resourceTypeWithoutResourcesIsNotShown)
{
    givenOrganizationShown();
    givenCamera();

    EXPECT_EQ(childLabels(siteNode(kSiteId)), std::vector<QString>{"Cameras"});
}

TEST_F(OrganizationTreeEntityBuilderTest, resourceTypeIsHiddenWithItsLastResource)
{
    givenOrganizationShown();
    const auto camera = givenCamera();
    addLayout("layout");

    resourcePool()->removeResource(camera);

    EXPECT_EQ(childLabels(siteNode(kSiteId)), std::vector<QString>{"Layouts"});
}

TEST_F(OrganizationTreeEntityBuilderTest, siteWithoutContextHasNoChildren)
{
    sitesWithoutContext.insert(kSiteId);
    givenCamera();
    givenOrganizationShown();

    EXPECT_TRUE(hasNoChildren()(uniqueMatchingIndex(siteNode(kSiteId))));
    EXPECT_TRUE(hasChildren()(uniqueMatchingIndex(siteNode(kOtherSiteId))));
}

TEST_F(OrganizationTreeEntityBuilderTest, siteWithReplacedContextShowsResourcesOfNewContext)
{
    sourceSiteIds.append(kThirdSiteId);
    auto oldContext = givenSiteContext(kThirdSiteId, "Old camera");
    givenOrganizationShown();
    ASSERT_EQ(cameraNames(kThirdSiteId), std::vector<QString>{"Old camera"});

    // The Site is lost and found again, as the Cloud reports it: the Site is removed before its
    // context is destroyed, and the new context may get the same address.
    removeSite(kThirdSiteId);
    oldContext.reset();
    const auto newContext = givenSiteContext(kThirdSiteId, "New camera");
    addSite(kThirdSiteId);

    EXPECT_EQ(cameraNames(kThirdSiteId), std::vector<QString>{"New camera"});
}

TEST_F(OrganizationTreeEntityBuilderTest, resourcesOfRemovedSiteAreReleased)
{
    sourceSiteIds.append(kThirdSiteId);
    auto context = givenSiteContext(kThirdSiteId, "Camera");
    givenOrganizationShown();
    ASSERT_EQ(cameraNames(kThirdSiteId), std::vector<QString>{"Camera"});
    const QWeakPointer<QnResource> camera =
        context->resourcePool()->getAllCameras(QnResourcePtr(), true).first().toWeakRef();

    removeSite(kThirdSiteId);
    context.reset();

    EXPECT_TRUE(camera.isNull());
}

} // namespace nx::vms::client::mobile::test
