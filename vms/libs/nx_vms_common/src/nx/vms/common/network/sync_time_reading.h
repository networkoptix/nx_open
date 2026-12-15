// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>

namespace nx::vms::common {

/** A Server's reply with the Site time, and when the exchange happened by the steady clock. */
struct SyncTimeReading
{
    /** The Site time the Server put in its reply. */
    std::chrono::milliseconds siteTime{0};

    /** When the request left the HTTP client pool's queue and was sent. */
    std::chrono::steady_clock::time_point sentAt;

    /** When the reply was received. */
    std::chrono::steady_clock::time_point receivedAt;
};

} // namespace nx::vms::common
