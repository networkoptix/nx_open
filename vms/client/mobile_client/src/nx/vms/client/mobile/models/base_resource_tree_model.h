// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QIdentityProxyModel>

#include <nx/utils/impl_ptr.h>
#include <nx/vms/client/core/resource_views/entity_item_model/entity/abstract_entity.h>

class QnResource;

namespace nx::vms::client::mobile {

/** Resource Tree model, which shows the tree of the root entity set by a descendant. */
class BaseResourceTreeModel: public QIdentityProxyModel
{
    Q_OBJECT
    using base_type = QIdentityProxyModel;

public:
    BaseResourceTreeModel(QObject* parent = nullptr);
    virtual ~BaseResourceTreeModel() override;

    static void registerQmlType();

    virtual QHash<int, QByteArray> roleNames() const override;
    virtual QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Q_INVOKABLE QModelIndex resourceIndex(QnResource* resource) const;

signals:
    void rootEntityUpdated();

protected:
    void setRootEntity(core::entity_item_model::AbstractEntityPtr root);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
