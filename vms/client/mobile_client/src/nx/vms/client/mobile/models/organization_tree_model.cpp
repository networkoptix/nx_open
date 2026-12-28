// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organization_tree_model.h"

#include <utility>

#include <QtQml/QtQml>

#include <nx/utils/scoped_connections.h>
#include <nx/vms/client/core/cross_system/resource_tree/cloud_systems_source.h>
#include <nx/vms/client/mobile/resource_views/entity_resource_tree/organization_tree_entity_builder.h>
#include <nx/vms/client/mobile/session/organization_structure_watcher.h>

namespace nx::vms::client::mobile {

struct OrganizationTreeModel::Private
{
    OrganizationTreeModel* const q;
    const std::unique_ptr<entity_resource_tree::OrganizationTreeEntityBuilder> builder;
    const SitesSourceFactory sitesSourceFactory;

    OrganizationStructureWatcher* structureWatcher = nullptr;
    nx::utils::ScopedConnections structureConnections;

    /** The tree is built while the structure is not known, all the Sites are at the top level. */
    bool isBuiltWithoutStructure = false;

    void setStructureWatcher(OrganizationStructureWatcher* value)
    {
        structureConnections.reset();
        structureWatcher = value;

        if (value)
        {
            // Otherwise the Sites would be shown at the top level and then moved to their
            // Folders one by one, each move making the view rebuild its rows.
            structureConnections.add(QObject::connect(value,
                &OrganizationStructureWatcher::loaded,
                q,
                [this]() { updateRootEntity(); }));

            // The same if the structure becomes known later, e.g. the Cloud was offline. Rebuilt
            // before the items of the tree handle the change, as they are connected after.
            structureConnections.add(QObject::connect(value,
                &OrganizationStructureWatcher::changed,
                q,
                [this]()
                {
                    if (isBuiltWithoutStructure)
                        updateRootEntity();
                }));

            // Normally unset by the user when the session ends, see
            // `OrganizationSessionManager::structureWatcher()`. This is for a watcher destroyed
            // while it is still set: the tree, which uses it, is cleared.
            structureConnections.add(QObject::connect(value,
                &QObject::destroyed,
                q,
                [this]()
                {
                    setStructureWatcher(nullptr);
                    emit q->structureWatcherChanged();
                }));
        }

        updateRootEntity();
    }

    void updateRootEntity()
    {
        if (!structureWatcher || !structureWatcher->isLoaded())
        {
            isBuiltWithoutStructure = false;
            q->setRootEntity({});
            return;
        }

        isBuiltWithoutStructure = !structureWatcher->isKnown();
        q->setRootEntity(builder->createRootTreeEntity(
            structureWatcher, sitesSourceFactory(structureWatcher->organizationId())));
    }
};

OrganizationTreeModel::OrganizationTreeModel(QObject* parent):
    OrganizationTreeModel(
        std::make_unique<entity_resource_tree::OrganizationTreeEntityBuilder>(),
        [](nx::Uuid organizationId) -> core::entity_item_model::UniqueStringSourcePtr
        {
            return std::make_shared<core::entity_resource_tree::CloudSystemsSource>(
                organizationId);
        },
        parent)
{
}

OrganizationTreeModel::OrganizationTreeModel(
    std::unique_ptr<entity_resource_tree::OrganizationTreeEntityBuilder> builder,
    SitesSourceFactory sitesSourceFactory,
    QObject* parent):
    base_type(parent),
    d(new Private{
        .q = this,
        .builder = std::move(builder),
        .sitesSourceFactory = std::move(sitesSourceFactory),
    })
{
}

OrganizationTreeModel::~OrganizationTreeModel()
{
    // The tree is built by the builder, so it must be destroyed first.
    setRootEntity({});
}

void OrganizationTreeModel::registerQmlType()
{
    qmlRegisterType<OrganizationTreeModel>("nx.vms.client.mobile", 1, 0, "OrganizationTreeModel");
}

OrganizationStructureWatcher* OrganizationTreeModel::structureWatcher() const
{
    return d->structureWatcher;
}

void OrganizationTreeModel::setStructureWatcher(OrganizationStructureWatcher* value)
{
    if (d->structureWatcher == value)
        return;

    d->setStructureWatcher(value);
    emit structureWatcherChanged();
}

} // namespace nx::vms::client::mobile
