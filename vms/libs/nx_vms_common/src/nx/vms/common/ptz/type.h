// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <array>

#include <nx/vms/api/types/ptz_api_type.h>

namespace nx::vms::common {
namespace ptz {

using Type = nx::vms::api::PtzApiType;
using Types = nx::vms::api::PtzApiTypes;

static const std::array<Type, 2> kAllTypes = {Type::operational, Type::configurational};

} // namespace ptz
} // namespace nx::vms::common
