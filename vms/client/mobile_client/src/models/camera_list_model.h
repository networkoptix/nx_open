// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QSortFilterProxyModel>

#include <common/common_globals.h>
#include <nx/utils/impl_ptr.h>
#include <nx/utils/uuid.h>
#include <nx/vms/api/types/resource_types.h>
#include <nx/vms/client/core/context_from_qml_handler.h>
#include <nx/vms/client/mobile/window_context_aware.h>

Q_MOC_INCLUDE("core/resource/layout_resource.h")
Q_MOC_INCLUDE("nx/vms/client/core/system_context.h")

namespace nx::vms::client::core { class SystemContext; }

class QnResource;
class QnLayoutResource;
class QnCameraListModelPrivate;

class QnCameraListModel: public QSortFilterProxyModel,
    public nx::vms::client::mobile::WindowContextAware,
    public nx::vms::client::core::ContextFromQmlHandler
{
    Q_OBJECT
    using base_type = QSortFilterProxyModel;

    Q_PROPERTY(UuidList filterIds
        READ filterIds
        WRITE setFilterIds
        NOTIFY filterIdsChanged)
    Q_PROPERTY(QnLayoutResource* layout
        READ rawLayout
        WRITE setRawLayout
        NOTIFY layoutChanged)

    /** The Site whose available cameras are listed without a layout; the current one if null. */
    Q_PROPERTY(nx::vms::client::core::SystemContext* systemContext READ systemContext WRITE
            setSystemContext NOTIFY systemContextChanged)

    Q_PROPERTY(int count
        READ count
        NOTIFY countChanged)
    Q_PROPERTY(int totalCount
        READ totalCount
        NOTIFY totalCountChanged)
    Q_PROPERTY(UuidList selectedIds
        READ selectedIds
        WRITE setSelectedIds
        NOTIFY selectedIdsChanged)

public:
    static void registerQmlType();

    QnCameraListModel(QObject* parent = nullptr);
    virtual ~QnCameraListModel() override;

    virtual QHash<int, QByteArray> roleNames() const override;
    virtual QVariant data(const QModelIndex& index, int role) const override;

    QnLayoutResource* rawLayout() const;
    void setRawLayout(QnLayoutResource* value);

    nx::vms::client::core::SystemContext* systemContext() const;
    void setSystemContext(nx::vms::client::core::SystemContext* value);

    UuidList filterIds() const;
    void setFilterIds(const UuidList& ids);

    UuidList selectedIds() const;
    void setSelectedIds(const UuidList& value);

    int count() const;
    int totalCount() const;

    Q_INVOKABLE void setSelected(int row, bool selected);
    Q_INVOKABLE int rowByResource(QnResource* resource) const;
    Q_INVOKABLE nx::Uuid resourceIdByRow(int row) const;

    Q_INVOKABLE QnResource* nextResource(QnResource* resource) const;
    Q_INVOKABLE QnResource* previousResource(QnResource* resource) const;

public slots:
    void refreshThumbnail(int row);
    void refreshThumbnails(int from, int to);

signals:
    void layoutChanged();
    void systemContextChanged();
    void countChanged();
    void totalCountChanged();
    void filterIdsChanged();
    void selectedIdsChanged();
    void systemContextsSetChanged();

protected:
    virtual bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;
    virtual bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};
