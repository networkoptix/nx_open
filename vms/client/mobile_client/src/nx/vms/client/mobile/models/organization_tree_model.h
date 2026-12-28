// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <functional>
#include <memory>

#include <nx/utils/impl_ptr.h>
#include <nx/utils/uuid.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/unique_key_source.h>

#include "base_resource_tree_model.h"

Q_MOC_INCLUDE("nx/vms/client/mobile/session/organization_structure_watcher.h")

namespace nx::vms::client::mobile {

class OrganizationStructureWatcher;

namespace entity_resource_tree { class OrganizationTreeEntityBuilder; }

/**
 * Resource Tree of the Organization of `structureWatcher`, see `OrganizationTreeEntityBuilder`.
 * The tree is built once the structure is loaded, so the Sites are placed in their Folders at
 * once; it is empty until then. If the loaded structure is not known, the tree is built anew
 * when it becomes known.
 */
class OrganizationTreeModel: public BaseResourceTreeModel
{
    Q_OBJECT
    using base_type = BaseResourceTreeModel;

    Q_PROPERTY(nx::vms::client::mobile::OrganizationStructureWatcher* structureWatcher READ
            structureWatcher WRITE setStructureWatcher NOTIFY structureWatcherChanged)

public:
    explicit OrganizationTreeModel(QObject* parent = nullptr);
    virtual ~OrganizationTreeModel() override;

    static void registerQmlType();

    /** The tree is cleared when the watcher is destroyed. */
    OrganizationStructureWatcher* structureWatcher() const;
    void setStructureWatcher(OrganizationStructureWatcher* value);

signals:
    void structureWatcherChanged();

protected:
    // For the tests, which have no Cloud.

    /** Makes the source of the ids of the Sites of the Organization. */
    using SitesSourceFactory =
        std::function<core::entity_item_model::UniqueStringSourcePtr(nx::Uuid organizationId)>;

    OrganizationTreeModel(
        std::unique_ptr<entity_resource_tree::OrganizationTreeEntityBuilder> builder,
        SitesSourceFactory sitesSourceFactory,
        QObject* parent = nullptr);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
