// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <functional>

#include <QtCore/QObject>
#include <QtCore/QString>

#include <nx/utils/impl_ptr.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/abstract_entity.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/unique_key_source.h>

namespace nx::vms::client::core { class SystemContext; }

namespace nx::vms::client::mobile {

class OrganizationStructureWatcher;

namespace entity_resource_tree {

/**
 * Builds the Resource Tree of an Organization: its Folders, Sites, and the resource type groups
 * of the Sites with the resources.
 */
class OrganizationTreeEntityBuilder: public QObject
{
    Q_OBJECT
    using base_type = QObject;
    using AbstractEntityPtr = core::entity_item_model::AbstractEntityPtr;

public:
    /**
     * The grouping of the Sites needs a fixed number of levels. Folders nested deeper are not
     * shown: their Sites are shown in their ancestor of this depth.
     */
    static constexpr int kMaxFolderDepth = 16;

    /**
     * Finds the context which holds the resources of the Site, null if there is none. The tests,
     * which have no Cloud, provide their own.
     */
    using SystemContextResolver = std::function<core::SystemContext*(const QString& siteId)>;

    /** Takes the resources of the Sites from their cross-system contexts. */
    OrganizationTreeEntityBuilder();

    explicit OrganizationTreeEntityBuilder(SystemContextResolver systemContextResolver);

    virtual ~OrganizationTreeEntityBuilder() override;

    /**
     * @param structureWatcher Folders and Sites of the Organization, it must outlive the entity.
     * @param sitesSource Ids of the Sites to show, the Sites which are not in the structure are
     *     shown at the top level.
     */
    AbstractEntityPtr createRootTreeEntity(const OrganizationStructureWatcher* structureWatcher,
        core::entity_item_model::UniqueStringSourcePtr sitesSource) const;

private:
    /** Resource type groups of the Site. */
    AbstractEntityPtr createResourceTreeEntity(core::SystemContext* systemContext) const;

    AbstractEntityPtr createCamerasGroupEntity(core::SystemContext* systemContext) const;
    AbstractEntityPtr createLayoutsGroupEntity(core::SystemContext* systemContext) const;

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace entity_resource_tree
} // namespace nx::vms::client::mobile
