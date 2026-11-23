// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/kit/ini_config.h>

namespace nx::vms::rules {

struct NX_VMS_RULES_API Ini: public nx::kit::IniConfig
{
    Ini(): IniConfig("nx_vms_rules.ini") { reload(); }

    NX_INI_FLAG(false, showSystemRules,
        "Show system rules in the rules editor.");

    NX_INI_FLAG(false, showHiddenTextFields,
        "Show hidden text fields in VMS rules dialog");

    NX_INI_INT(5, analyticsEventInactivityS,
        "Timeout in seconds for analytics events to auto generate Stop event.");

    NX_INI_INT(40'000,
        maxPendingAnalyticsObjectEvents,
        "Per-server limit on analytics object updates waiting for the rules engine. The same\n"
        "limit applies independently to active tracks plus their pending stop events.\n"
        "For example, 200 cameras reporting 100 new objects each use 20,000 of each limit.\n"
        "These are counts at one time. The minimum is 1. Restart the server to apply.");

    NX_INI_FLAG(false, integrationActions, "Enable Integration Actions.");

    NX_INI_INT(5000, aggregationLimit,
        "Maximum number of events in the aggregated event list. When the list reaches twice\n"
        "this limit, it is truncated to keep the earliest and latest events.");
};

NX_VMS_RULES_API Ini& ini();

} // namespace nx::vms::rules
