// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QIdentityProxyModel>

#include <nx/utils/impl_ptr.h>

namespace nx::vms::client::mobile {

/**
 * Tree model for QML TreeView, which mishandles a layout change of several parents, e.g. the one
 * QSortFilterProxyModel reports for a move of rows between parents: the view loses the rows moved
 * to the top level and shows no expand arrow for a parent which gets its first children. The
 * adapter reports such a change as a change of the whole layout, which the view handles by
 * rebuilding its rows, keeping the expanded ones.
 *
 * Needed for Qt 6.11.3, `TreeViewModelAdapterTest` fails once it is not needed.
 */
class TreeViewModelAdapter: public QIdentityProxyModel
{
    Q_OBJECT
    using base_type = QIdentityProxyModel;

public:
    explicit TreeViewModelAdapter(QObject* parent = nullptr);
    virtual ~TreeViewModelAdapter() override;

    static void registerQmlType();

    virtual void setSourceModel(QAbstractItemModel* sourceModel) override;

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
