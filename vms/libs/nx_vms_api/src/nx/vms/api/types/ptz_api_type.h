// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QFlags>

#include <nx/reflect/enum_instrument.h>
#include <nx/utils/json/flags.h>

namespace nx::vms::api {

NX_REFLECTION_ENUM_CLASS(PtzApiType,
    /**%apidoc Standard runtime PTZ control. */
    operational = 1 << 0,

    /**%apidoc Alternative PTZ control mode (may have different coordinate ranges). */
    configurational = 1 << 1);

Q_DECLARE_FLAGS(PtzApiTypes, PtzApiType)
Q_DECLARE_OPERATORS_FOR_FLAGS(PtzApiTypes)

} // namespace nx::vms::api
