// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "resource_tree_model.h"

#include <nx/vms/client/mobile/resource_views/entity_resource_tree/resource_tree_entity_builder.h>
#include <nx/vms/client/mobile/system_context.h>
#include <nx/vms/client/mobile/window_context.h>

namespace nx::vms::client::mobile {

struct ResourceTreeModel::Private
{
    std::unique_ptr<entity_resource_tree::ResourceTreeEntityBuilder> treeBuilder;
};

ResourceTreeModel::ResourceTreeModel(QObject* parent):
    base_type(parent),
    WindowContextAware(WindowContext::fromQmlContext(this)),
    d(new Private{})
{
}

ResourceTreeModel::~ResourceTreeModel()
{
    // The tree is built by the builder, so it must be destroyed first.
    setRootEntity({});
}

void ResourceTreeModel::onContextReady()
{
    d->treeBuilder = std::make_unique<entity_resource_tree::ResourceTreeEntityBuilder>(
        windowContext()->mainSystemContext());

    const auto updateRootEntity =
        [this]()
        {
            if (const auto user = windowContext()->mainSystemContext()->user())
            {
                d->treeBuilder->setUser(user);
                setRootEntity(d->treeBuilder->createTreeEntity());
            }
            else
            {
                setRootEntity({});
            }
        };

    updateRootEntity();

    connect(windowContext()->mainSystemContext(), &SystemContext::userChanged,
        this, updateRootEntity);
}

} // namespace nx::vms::client::mobile
