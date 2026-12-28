// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organization_tree_entity_builder.h"

#include <algorithm>

#include <core/resource/camera_resource.h>
#include <core/resource/layout_resource.h>
#include <core/resource/user_resource.h>
#include <nx/vms/client/core/client_core_globals.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/composition_entity.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/flattening_group_entity.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/group_grouping_entity.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/grouping_entity.h>
#include <nx/vms/client/core/resource_views/entity_item_model/item/generic_item/generic_item.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/camera_resource_index.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/item_order/resource_tree_item_order.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/recorder_item_data_helper.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/resource_grouping/resource_grouping.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/resource_grouping/resource_grouping_data.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/resource_source/resource_sources/camera_resource_source.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/resource_source/resource_sources/layout_resource_source.h>
#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/resource_views/entity_resource_tree/resource_tree_item_factory.h>
#include <nx/vms/client/mobile/session/organization_structure_watcher.h>
#include <nx/vms/client/mobile/system_context.h>

namespace {

using namespace nx::vms::client::core;
using namespace nx::vms::client::core::entity_item_model;
using namespace nx::vms::client::core::entity_resource_tree;
using namespace nx::vms::client::mobile::entity_resource_tree;

using nx::vms::client::mobile::OrganizationStructureWatcher;

using ResourceItemCreator = std::function<AbstractItemPtr(const QnResourcePtr&)>;

using GroupItemCreator = std::function<AbstractItemPtr(const QString&)>;

UniqueResourceSourcePtr layoutsSource(const QnResourcePool* resourcePool)
{
    return std::make_shared<ResourceSourceAdapter>(std::make_unique<LayoutResourceSource>(
        resourcePool, /*parentUser*/ QnUserResourcePtr(), /*includeShared*/ true));
}

/** Base of the source, so the index is created before the source and destroyed after it. */
struct CameraResourceIndexHolder
{
    const std::unique_ptr<CameraResourceIndex> cameraResourceIndex;
};

/** All the Cameras of a Site, with the index which only they use. */
class SiteCamerasSource: private CameraResourceIndexHolder, public ResourceSourceAdapter
{
public:
    explicit SiteCamerasSource(const QnResourcePool* resourcePool):
        CameraResourceIndexHolder{std::make_unique<CameraResourceIndex>(resourcePool)},
        ResourceSourceAdapter(std::make_unique<CameraResourceSource>(
            cameraResourceIndex.get(), QnMediaServerResourcePtr()))
    {
    }

    const CameraResourceIndex* index() const { return cameraResourceIndex.get(); }
};

ResourceItemCreator resourceItemCreator(ResourceTreeItemFactory* factory)
{
    return
        [factory](const QnResourcePtr& resource) { return factory->createResourceItem(resource); };
}

GroupItemCreator recorderGroupItemCreator(
    ResourceTreeItemFactory* factory,
    const QSharedPointer<RecorderItemDataHelper>& recorderResourceIndex)
{
    return
        [factory, recorderResourceIndex](const QString& groupId) -> AbstractItemPtr
        {
            return factory->createRecorderItem(groupId, recorderResourceIndex);
        };
}

GroupItemCreator userDefinedGroupItemCreator(ResourceTreeItemFactory* factory)
{
    return
        [factory](const QString& compositeGroupId) -> AbstractItemPtr
        {
            return factory->createResourceGroupItem(compositeGroupId);
        };
}

/** Invalidates the data which depends on the Organization structure when it is changed. */
InvalidatorPtr structureInvalidator(const OrganizationStructureWatcher* structureWatcher)
{
    auto result = std::make_shared<Invalidator>();
    result->connections()->add(QObject::connect(structureWatcher,
        &OrganizationStructureWatcher::changed,
        [invalidator = result.get()]() { invalidator->invalidate(); }));

    return result;
}

} // namespace

namespace nx::vms::client::mobile {
namespace entity_resource_tree {

struct OrganizationTreeEntityBuilder::Private
{
    const SystemContextResolver systemContextResolver;
    std::unique_ptr<ResourceTreeItemFactory> itemFactory;
};

OrganizationTreeEntityBuilder::OrganizationTreeEntityBuilder():
    OrganizationTreeEntityBuilder(
        [](const QString& siteId) { return appContext()->systemContextByCloudSystemId(siteId); })
{
}

OrganizationTreeEntityBuilder::OrganizationTreeEntityBuilder(
    SystemContextResolver systemContextResolver):
    base_type(),
    d(new Private{
        .systemContextResolver = std::move(systemContextResolver),
        .itemFactory =
            std::make_unique<ResourceTreeItemFactory>(appContext()->currentSystemContext()),
    })
{
    // TODO: #amalov Share item factory between builders. Make it system context unaware.
}

OrganizationTreeEntityBuilder::~OrganizationTreeEntityBuilder()
{
}

AbstractEntityPtr OrganizationTreeEntityBuilder::createRootTreeEntity(
    const OrganizationStructureWatcher* structureWatcher, UniqueStringSourcePtr sitesSource) const
{
    using SitesEntity = GroupGroupingEntity<QString /*folderId*/, QString /*siteId*/>;

    // The Site is placed in its Folder anew whenever the structure is changed: the change of the
    // role is reported even if its value is the same, e.g. when the Folder is moved.
    const auto siteItemCreator = [this, structureWatcher](const QString& siteId) -> AbstractItemPtr
    {
        return d->itemFactory->createOrganizationSiteItem(
            siteId,
            [structureWatcher, siteId]() -> QVariant
            {
                // The deepest Folder which is shown.
                const auto& sitePath = structureWatcher->siteFolderPath(siteId);
                if (sitePath.empty())
                    return QString();

                const auto depth = std::min(sitePath.size(), std::size_t{kMaxFolderDepth});
                return sitePath[depth - 1].toSimpleString();
            },
            structureInvalidator(structureWatcher));
    };

    const auto siteContentCreator = [this](const QString& siteId) -> AbstractEntityPtr
    {
        return createResourceTreeEntity(d->systemContextResolver(siteId));
    };

    // Each Folder of the Site path is a grouping level, from the top-level Folder. The groups are
    // looked up among the children of their parent only, so a Folder id identifies its group.
    const GroupingRule<QString, QString> folderRule{
        .itemClassifier = [structureWatcher](const QString& siteId, int depth) -> QString
        {
            const auto& sitePath = structureWatcher->siteFolderPath(siteId);
            return depth < std::ssize(sitePath) ? sitePath[depth].toSimpleString() : QString();
        },
        .groupKeyToItemTransform =
            [this, structureWatcher](const QString& folderId) -> AbstractItemPtr
        {
            return d->itemFactory->createOrganizationFolderItem(
                folderId,
                [structureWatcher, id = nx::Uuid::fromStringSafe(folderId)]() -> QVariant
                { return structureWatcher->folderName(id); },
                structureInvalidator(structureWatcher));
        },
        .groupKeyRole = OrganizationFolderIdRole,
        .dimension = kMaxFolderDepth,
        .groupItemOrder = numericOrder(),
    };

    auto sitesEntity = std::make_unique<SitesEntity>(siteItemCreator,
        siteContentCreator,
        SiteIdRole,
        numericOrder(),
        SitesEntity::GroupingRuleStack{folderRule});

    sitesEntity->installItemSource(sitesSource);

    return sitesEntity;
}

AbstractEntityPtr OrganizationTreeEntityBuilder::createResourceTreeEntity(
    core::SystemContext* systemContext) const
{
    // The resources of a Site without a context are not known.
    if (!systemContext)
        return std::make_unique<CompositionEntity>();

    auto treeEntity = std::make_unique<CompositionEntity>();
    treeEntity->addSubEntity(createLayoutsGroupEntity(systemContext));
    treeEntity->addSubEntity(createCamerasGroupEntity(systemContext));

    return treeEntity;
}

AbstractEntityPtr OrganizationTreeEntityBuilder::createCamerasGroupEntity(
    core::SystemContext* systemContext) const
{
    using GroupingRule = GroupingRule<QString, QnResourcePtr>;
    using GroupingRuleStack = GroupingEntity<QString, QnResourcePtr>::GroupingRuleStack;

    const auto source = std::make_shared<SiteCamerasSource>(systemContext->resourcePool());

    // Uses the index only to connect to it, so it may outlive the source which owns the index.
    const auto recorderItemDataHelper =
        QSharedPointer<RecorderItemDataHelper>::create(source->index());

    GroupingRuleStack groupingRuleStack;

    groupingRuleStack.push_back(
        {resource_grouping::getUserDefinedGroupId,
        userDefinedGroupItemCreator(d->itemFactory.get()),
        core::ResourceTreeCustomGroupIdRole,
        resource_grouping::kUserDefinedGroupingDepth,
        numericOrder()});

    const GroupingRule recordersGroupingRule = {resource_grouping::getRecorderCameraGroupId,
        recorderGroupItemCreator(d->itemFactory.get(), recorderItemDataHelper),
        core::CameraGroupIdRole,
        1, //< Dimension.
        numericOrder()};
    groupingRuleStack.push_back(recordersGroupingRule);

    auto camerasGroupingEntity = std::make_unique<GroupingEntity<QString, QnResourcePtr>>(
        resourceItemCreator(d->itemFactory.get()),
        core::ResourceRole,
        serverResourcesOrder(),
        groupingRuleStack);

    camerasGroupingEntity->installItemSource(source);

    return makeFlatteningGroup(d->itemFactory->createOrganizationCamerasItem(),
        std::move(camerasGroupingEntity),
        FlatteningGroupEntity::AutoFlatteningPolicy::noChildrenPolicy);
}

AbstractEntityPtr OrganizationTreeEntityBuilder::createLayoutsGroupEntity(
    core::SystemContext* systemContext) const
{
    using GroupingRuleStack = GroupingEntity<QString, QnResourcePtr>::GroupingRuleStack;

    const auto layoutItemCreator =
        [this, baseItemCreator = resourceItemCreator(d->itemFactory.get())]
        (const QnResourcePtr& resource)
    {
        const auto layout = resource.objectCast<QnLayoutResource>();
        NX_ASSERT(layout);
        if (layout->hasFlags(Qn::cross_system))
            return d->itemFactory->createCloudLayoutItem(layout);
        else
            return baseItemCreator(layout);
    };

    GroupingRuleStack groupingRuleStack;
    groupingRuleStack.push_back({resource_grouping::getUserDefinedGroupId,
        userDefinedGroupItemCreator(d->itemFactory.get()),
        core::ResourceTreeCustomGroupIdRole,
        resource_grouping::kUserDefinedGroupingDepth,
        numericOrder()});

    auto layoutsGroupingList = std::make_unique<GroupingEntity<QString, QnResourcePtr>>(
        layoutItemCreator,
        core::ResourceRole,
        layoutsOrder(),
        groupingRuleStack);

    layoutsGroupingList->installItemSource(layoutsSource(systemContext->resourcePool()));

    return makeFlatteningGroup(d->itemFactory->createLayoutsItem(),
        std::move(layoutsGroupingList),
        FlatteningGroupEntity::AutoFlatteningPolicy::noChildrenPolicy);
}

} // namespace entity_resource_tree
} // namespace nx::vms::client::mobile
