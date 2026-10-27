// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

namespace nx::vms::api { enum class PtzApiType; }

namespace nx::vms::common {
namespace ptz {

enum class Command;
enum class Component;
enum class DataField;
enum class LimitsType;
using Type = nx::vms::api::PtzApiType;

struct Options;
struct Override;
struct Vector;

} // namespace ptz
} // namespace nx::vms::common
