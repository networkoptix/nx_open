// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <exception>
#include <type_traits>
#include <typeinfo>
#include <utility>

#ifndef Q_MOC_RUN
    #include <stdexec/execution.hpp>
#endif

#include <nx/utils/log/log.h>

namespace nx::network::aio::detail {

/**
 * The call a PostingScheduler posts: completes with set_value when run, or with set_stopped if
 * stop was requested meanwhile or the call is destroyed unrun.
 */
template<typename Operation>
class PostedCompletion
{
public:
    explicit PostedCompletion(Operation* operation) noexcept: m_operation(operation) {}

    PostedCompletion(PostedCompletion&& other) noexcept:
        m_operation(std::exchange(other.m_operation, nullptr))
    {
    }

    PostedCompletion(const PostedCompletion&) = delete;
    PostedCompletion& operator=(const PostedCompletion&) = delete;
    PostedCompletion& operator=(PostedCompletion&&) = delete;

    ~PostedCompletion()
    {
        if (m_operation)
            stdexec::set_stopped(std::move(m_operation->receiver));
    }

    void operator()() noexcept
    {
        auto* operation = std::exchange(m_operation, nullptr);
        if (stdexec::get_stop_token(stdexec::get_env(operation->receiver)).stop_requested())
            stdexec::set_stopped(std::move(operation->receiver));
        else
            stdexec::set_value(std::move(operation->receiver));
    }

private:
    Operation* m_operation;
};

/**
 * Scheduler moving a coroutine to the AIO thread of `Target` with `Post{}(target, call)`, which
 * queues `call` there. A stop does not remove the posted call: it completes with set_stopped when
 * run. If posting throws a std::exception, it logs an error and completes with set_stopped.
 */
template<typename Target, typename Post>
class PostingScheduler
{
public:
    using scheduler_concept = stdexec::scheduler_t;

    explicit PostingScheduler(Target* target) noexcept: m_target(target) {}

    bool operator==(const PostingScheduler&) const noexcept = default;

    struct Sender
    {
        using sender_concept = stdexec::sender_t;
        using completion_signatures =
            stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_stopped_t()>;

        Target* target;

        // A named type: with `auto get_env()` returning stdexec::prop, GCC reports "satisfaction
        // value changed", as checking the scheduler concept needs this return type.
        struct Env
        {
            Target* target;

            auto query(stdexec::get_completion_scheduler_t<stdexec::set_value_t>) const noexcept
            {
                return PostingScheduler{target};
            }
        };

        [[nodiscard]] Env get_env() const noexcept { return {target}; }

        template<stdexec::receiver Receiver>
        struct Operation
        {
            using operation_state_concept = stdexec::operation_state_t;

            Target* target;
            Receiver receiver;

            void start() & noexcept
            {
                if (stdexec::get_stop_token(stdexec::get_env(receiver)).stop_requested())
                {
                    stdexec::set_stopped(std::move(receiver));
                    return;
                }

                try
                {
                    Post{}(target, PostedCompletion<Operation>(this));
                }
                catch (const std::exception& e)
                {
                    // The call was destroyed unrun and has completed with set_stopped; `this` may
                    // be gone.
                    NX_ERROR(
                        typeid(PostingScheduler), "Cannot hop to the AIO thread: %1", e.what());
                }
            }
        };

        template<stdexec::receiver Receiver>
        auto connect(Receiver&& r) noexcept -> Operation<std::decay_t<Receiver>>
        {
            return {target, std::forward<Receiver>(r)};
        }
    };

    Sender schedule() const noexcept { return {m_target}; }

private:
    Target* m_target;
};

} // namespace nx::network::aio::detail
