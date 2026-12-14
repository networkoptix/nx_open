// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "types.h"

#include "detail/globals_structures.h"
#include "detail/resources_structures.h"

namespace nx::vms::client::core::jsapi {

void registerTypes()
{
    registerType<Error>();
    registerType<Resource>();
    registerType<ResourceResult>();
    registerType<ParameterResult>();
}

} // namespace nx::vms::client::core::jsapi
