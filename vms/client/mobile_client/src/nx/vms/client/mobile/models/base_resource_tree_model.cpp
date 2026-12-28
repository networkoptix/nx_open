// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "base_resource_tree_model.h"

#include <QtQml/QtQml>

#include <core/resource/resource.h>
#include <nx/vms/client/core/client_core_globals.h>
#include <nx/vms/client/core/common/models/item_model_algorithm.h>
#include <nx/vms/client/core/qml/qml_ownership.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity_item_model.h>

namespace nx::vms::client::mobile {

struct BaseResourceTreeModel::Private
{
    core::entity_item_model::AbstractEntityPtr rootEntity;
    std::unique_ptr<core::entity_item_model::EntityItemModel> baseTreeModel =
        std::make_unique<core::entity_item_model::EntityItemModel>();
};

BaseResourceTreeModel::BaseResourceTreeModel(QObject* parent): base_type(parent), d(new Private{})
{
    setSourceModel(d->baseTreeModel.get());
}

BaseResourceTreeModel::~BaseResourceTreeModel()
{
    setRootEntity({});
    setSourceModel({});
}

void BaseResourceTreeModel::registerQmlType()
{
    qmlRegisterUncreatableType<BaseResourceTreeModel>("nx.vms.client.mobile",
        1,
        0,
        "BaseResourceTreeModel",
        "Cannot create an instance of BaseResourceTreeModel");
}

QHash<int, QByteArray> BaseResourceTreeModel::roleNames() const
{
    auto roles = base_type::roleNames();
    roles.insert(core::RawResourceRole, "resource");
    return roles;
}

QVariant BaseResourceTreeModel::data(const QModelIndex& index, int role) const
{
    if (role == core::RawResourceRole)
    {
        if (const auto resource = data(index, core::ResourceRole).value<QnResourcePtr>())
            return QVariant::fromValue(core::withCppOwnership(resource.get()));
    }
    return base_type::data(index, role);
}

QModelIndex BaseResourceTreeModel::resourceIndex(QnResource* resource) const
{
    if (!resource)
        return {};

    // Compared by the object: the same camera on several Sites has the same id.
    for (const auto& index: core::item_model::getLeafIndexes(this))
    {
        if (data(index, core::ResourceRole).value<QnResourcePtr>().get() == resource)
            return index;
    }
    return {};
}

void BaseResourceTreeModel::setRootEntity(core::entity_item_model::AbstractEntityPtr root)
{
    d->baseTreeModel->setRootEntity({});
    d->rootEntity = std::move(root);
    d->baseTreeModel->setRootEntity(d->rootEntity.get());

    emit rootEntityUpdated();
}

} // namespace nx::vms::client::mobile
