// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QHash>

#include <nx/vms/api/types/resource_types.h>
#include <nx/vms/client/core/resource/resource_fwd.h>
#include <nx/vms/client/desktop/resource_dialogs/detailed_resource_tree_widget.h>

namespace nx::vms::client::desktop {

class FailoverPriorityDecoratorModel;

class FailoverPriorityViewWidget: public DetailedResourceTreeWidget
{
    Q_OBJECT
    using base_type = DetailedResourceTreeWidget;
    using FailoverPriorityMap = QHash<core::CameraResourcePtr, nx::vms::api::FailoverPriority>;

public:
    FailoverPriorityViewWidget(SystemContext* system, QWidget* parent);
    virtual ~FailoverPriorityViewWidget() override;

    FailoverPriorityMap modifiedFailoverPriority() const;

protected:
    virtual QAbstractItemModel* model() const override;
    virtual void setupHeader() override;

private:
    std::unique_ptr<FailoverPriorityDecoratorModel> m_failoverPriorityDecoratorModel;
};

} // namespace nx::vms::client::desktop
