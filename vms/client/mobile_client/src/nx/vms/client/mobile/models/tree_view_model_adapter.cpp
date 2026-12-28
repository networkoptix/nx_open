// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "tree_view_model_adapter.h"

#include <utility>

#include <QtQml/QtQml>

#include <nx/utils/scoped_connections.h>

namespace nx::vms::client::mobile {

struct TreeViewModelAdapter::Private
{
    TreeViewModelAdapter* const q;
    nx::utils::ScopedConnections sourceConnections;

    // Saved for the layout change which is in progress.
    QList<QPersistentModelIndex> parents;
    QModelIndexList proxyIndexes;
    QList<QPersistentModelIndex> sourceIndexes;

    /** Does the same as QIdentityProxyModel, except for the parents of the change. */
    void handleLayoutAboutToBeChanged(
        const QList<QPersistentModelIndex>& sourceParents, LayoutChangeHint hint)
    {
        // Only a change of one parent is reported as is; for several ones the empty list makes
        // the view rebuild all its rows.
        if (sourceParents.size() == 1)
            parents.append(QPersistentModelIndex(q->mapFromSource(sourceParents.first())));

        emit q->layoutAboutToBeChanged(parents, hint);

        proxyIndexes = q->persistentIndexList();
        sourceIndexes.reserve(proxyIndexes.size());
        for (const auto& proxyIndex: proxyIndexes)
            sourceIndexes.append(q->mapToSource(proxyIndex));
    }

    void handleLayoutChanged(LayoutChangeHint hint)
    {
        QModelIndexList newProxyIndexes;
        newProxyIndexes.reserve(sourceIndexes.size());
        for (const auto& sourceIndex: sourceIndexes)
            newProxyIndexes.append(q->mapFromSource(sourceIndex));

        q->changePersistentIndexList(proxyIndexes, newProxyIndexes);
        proxyIndexes.clear();
        sourceIndexes.clear();

        emit q->layoutChanged(std::exchange(parents, {}), hint);
    }
};

TreeViewModelAdapter::TreeViewModelAdapter(QObject* parent):
    base_type(parent),
    d(new Private{.q = this})
{
    // The layout changes are reported by the adapter itself.
    setHandleSourceLayoutChanges(false);
}

TreeViewModelAdapter::~TreeViewModelAdapter()
{
}

void TreeViewModelAdapter::registerQmlType()
{
    qmlRegisterType<TreeViewModelAdapter>("nx.vms.client.mobile", 1, 0, "TreeViewModelAdapter");
}

void TreeViewModelAdapter::setSourceModel(QAbstractItemModel* sourceModel)
{
    d->sourceConnections.reset();

    base_type::setSourceModel(sourceModel);

    if (!sourceModel)
        return;

    d->sourceConnections.add(connect(sourceModel,
        &QAbstractItemModel::layoutAboutToBeChanged,
        this,
        [this](const QList<QPersistentModelIndex>& parents, LayoutChangeHint hint)
        { d->handleLayoutAboutToBeChanged(parents, hint); }));

    d->sourceConnections.add(connect(sourceModel,
        &QAbstractItemModel::layoutChanged,
        this,
        [this](const QList<QPersistentModelIndex>& /*parents*/, LayoutChangeHint hint)
        { d->handleLayoutChanged(hint); }));
}

} // namespace nx::vms::client::mobile
