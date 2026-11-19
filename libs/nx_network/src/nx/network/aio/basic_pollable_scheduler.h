// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <utility>

#include <nx/network/aio/aio_thread.h>
#include <nx/network/aio/basic_pollable.h>
#include <nx/network/aio/detail/posting_scheduler.h>

namespace nx::network::aio {

namespace detail {

struct PostToPollable
{
    template<typename Call>
    void operator()(BasicPollable* pollable, Call&& call) const
    {
        pollable->post(std::forward<Call>(call));
    }
};

} // namespace detail

/**
 * Scheduler of a pollable's AIO thread:
 * <pre><code>
 * nx::coro::Task<> cancel(aio::Timer* timer)
 * {
 *     co_await stdexec::schedule(BasicPollableScheduler(timer));
 *     timer->cancelSync(); //< Does not block on the timer's own thread.
 * }
 * </code></pre>
 * Hops still queued when the pollable is stopped complete with set_stopped.
 */
using BasicPollableScheduler = detail::PostingScheduler<BasicPollable, detail::PostToPollable>;

} // namespace nx::network::aio
