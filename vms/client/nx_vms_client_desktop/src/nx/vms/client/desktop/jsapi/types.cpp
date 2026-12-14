// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "types.h"

#include <nx/vms/client/core/jsapi/types.h>

#include "detail/tab_structures.h"

namespace nx::vms::client::desktop::jsapi {

void registerTypes()
{
    core::jsapi::registerTypes();

    core::jsapi::registerType<State>();
    core::jsapi::registerType<Item>();
    core::jsapi::registerType<ItemResult>();
    core::jsapi::registerType<ItemParams>();
    core::jsapi::registerType<LayoutProperties>();
}

} // namespace nx::vms::client::desktop::jsapi
