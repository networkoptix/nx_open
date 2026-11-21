// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "unfinished_scopes.h"

#include <atomic>
#include <cstdlib>
#include <mutex>

#include <nx/utils/log/log.h>
#include <nx/utils/log/log_main.h>

namespace nx::coro {

namespace {

std::atomic<size_t> g_unfinishedCount{0};

void reportAtExit()
{
    if (const size_t count = g_unfinishedCount.load(); count > 0)
    {
        NX_WARNING(NX_SCOPE_TAG,
            "%1 closed task scopes still have tasks waiting on operations that never completed",
            count);
    }
}

} // namespace

size_t unfinishedTaskScopeCount()
{
    return g_unfinishedCount.load();
}

namespace detail {

void taskScopeClosed()
{
    // Registered after the logger's own handler, which creating the logger registers, so that it
    // runs first.
    static std::once_flag registered;
    std::call_once(registered,
        []()
        {
            nx::log::mainLogger();
            std::atexit(reportAtExit);
        });

    ++g_unfinishedCount;
}

void closedTaskScopeFinished()
{
    --g_unfinishedCount;
}

} // namespace detail

} // namespace nx::coro
