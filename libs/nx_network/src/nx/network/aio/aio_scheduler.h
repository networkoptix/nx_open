// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <utility>

#include <nx/network/aio/aio_service.h>
#include <nx/network/aio/aio_thread.h>
#include <nx/network/aio/detail/posting_scheduler.h>

#ifndef Q_MOC_RUN
    #include <stdexec/execution.hpp>
#endif

namespace nx::network::aio {

namespace detail {

struct PostToAioThread
{
    template<typename Call>
    void operator()(AbstractAioThread* thread, Call&& call) const
    {
        thread->post(nullptr, std::forward<Call>(call));
    }
};

} // namespace detail

/**
 * Scheduler of one AIO thread:
 * <pre><code>
 * nx::coro::Task<> stop(AbstractStreamSocket* socket)
 * {
 *     co_await stdexec::schedule(AioScheduler(socket->getAioThread()));
 *     socket->pleaseStopSync(); //< Does not block on the socket's own thread.
 * }
 * </code></pre>
 */
using AioScheduler = detail::PostingScheduler<AbstractAioThread, detail::PostToAioThread>;

/**
 * Scheduler of a random AIO thread of `service`, chosen by schedule(). Its own Sender reports this
 * scheduler as the completion scheduler, as std::execution requires.
 */
class AioServiceScheduler
{
public:
    using scheduler_concept = stdexec::scheduler_t;

    explicit AioServiceScheduler(AIOService* service) noexcept: m_service(service) {}

    bool operator==(const AioServiceScheduler&) const noexcept = default;

    struct Sender
    {
        using sender_concept = stdexec::sender_t;
        using completion_signatures =
            stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_stopped_t()>;

        AIOService* service;
        AioScheduler::Sender inner;

        // Named for the reason given at detail::PostingScheduler::Sender::Env.
        struct Env
        {
            AIOService* service;

            auto query(stdexec::get_completion_scheduler_t<stdexec::set_value_t>) const noexcept
            {
                return AioServiceScheduler{service};
            }
        };

        [[nodiscard]] Env get_env() const noexcept { return {service}; }

        template<stdexec::receiver Receiver>
        auto connect(Receiver&& r) noexcept
        {
            return inner.connect(std::forward<Receiver>(r));
        }
    };

    Sender schedule() const noexcept
    {
        return {m_service, AioScheduler{m_service->getRandomAioThread()}.schedule()};
    }

private:
    AIOService* m_service;
};

} // namespace nx::network::aio
