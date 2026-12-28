// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QAbstractListModel>

#include <core/resource/resource_fwd.h>
#include <utils/common/id.h>

namespace nx::vms::client::mobile { class SystemContext; }

class QnAvailableCameraListModelPrivate;
class QnAvailableCameraListModel: public QAbstractListModel
{
    Q_OBJECT

    typedef QAbstractListModel base_type;

public:
    explicit QnAvailableCameraListModel(QObject* parent = nullptr);
    virtual ~QnAvailableCameraListModel() override;

    virtual int rowCount(const QModelIndex& parent = QModelIndex{}) const override;
    virtual QVariant data(const QModelIndex& index, int role) const override;
    virtual QHash<int, QByteArray> roleNames() const override;

    void refreshResource(const QnResourcePtr& resource, int role = -1);

    QnLayoutResourcePtr layout() const;
    void setLayout(const QnLayoutResourcePtr& layout);

    /** The Site whose available cameras are listed without a layout; the current one if null. */
    nx::vms::client::mobile::SystemContext* systemContext() const;
    void setSystemContext(nx::vms::client::mobile::SystemContext* systemContext);

    /** System contexts of the cameras currently present in the model. */
    QList<nx::vms::client::mobile::SystemContext*> systemContexts() const;

signals:
    void systemContextAdded(nx::vms::client::mobile::SystemContext* systemContext);
    void systemContextRemoved(nx::vms::client::mobile::SystemContext* systemContext);

protected:
    virtual bool filterAcceptsResource(const QnResourcePtr& resource) const;

private:
    QScopedPointer<QnAvailableCameraListModelPrivate> d_ptr;
    Q_DECLARE_PRIVATE(QnAvailableCameraListModel)
};
