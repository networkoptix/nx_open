// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/utils/impl_ptr.h>
#include <nx/vms/client/core/context_from_qml_handler.h>
#include <nx/vms/client/mobile/window_context_aware.h>

#include "base_resource_tree_model.h"

namespace nx::vms::client::mobile {

/** Resource Tree of the Site the window is connected to. */
class ResourceTreeModel:
    public BaseResourceTreeModel,
    public WindowContextAware,
    public core::ContextFromQmlHandler
{
    Q_OBJECT
    using base_type = BaseResourceTreeModel;

public:
    ResourceTreeModel(QObject* parent = nullptr);
    virtual ~ResourceTreeModel() override;

protected:
    virtual void onContextReady() override;

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
