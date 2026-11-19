// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <vector>

#include "task.h"

namespace nx::coro {

namespace detail {

template<typename T>
struct RunAllContext
{
    std::vector<Task<T>> tasks;
    std::vector<std::optional<T>> results;
    std::atomic<size_t> next{0};

    std::mutex errorMutex; //< Guards firstError.
    std::exception_ptr firstError;
    stdexec::counting_scope* scope = nullptr; //< Of the workers; stopped on the first error.

    void storeError(std::exception_ptr error)
    {
        {
            std::lock_guard lock(errorMutex);
            if (!firstError)
                firstError = std::move(error);
        }
        scope->request_stop();
    }
};

struct RequestScopeStop
{
    stdexec::counting_scope* scope;

    void operator()() noexcept { scope->request_stop(); }
};

// Not a lambda: its captures would not outlive the lambda object.
template<typename T>
Task<> runAllWorker(RunAllContext<T>* context)
{
    for (;;)
    {
        const size_t i = context->next.fetch_add(1, std::memory_order_relaxed);
        if (i >= context->tasks.size())
            co_return;

        try
        {
            context->results[i] = co_await std::move(context->tasks[i]);
        }
        catch (...)
        {
            context->storeError(std::current_exception());
            co_return;
        }
    }
}

} // namespace detail

/**
 * Runs the tasks, at most `limit` at once (0: no limit), and returns their results in order.
 * Rethrows the first exception once all have finished.
 */
template<typename T>
Task<std::vector<T>> runAll(std::vector<Task<T>> tasks, size_t limit = 0)
{
    const size_t count = tasks.size();
    const size_t workerCount = (limit == 0 || limit > count) ? count : limit;

    detail::RunAllContext<T> context;
    context.tasks = std::move(tasks);
    context.results.resize(count);

    const auto outerToken = co_await currentStopToken();

    {
        // Its stop token reaches each worker.
        stdexec::counting_scope scope;
        context.scope = &scope;
        const StopToken::callback_type<detail::RequestScopeStop> onOuterStop(
            StopToken(outerToken), detail::RequestScopeStop{&scope});

        try
        {
            for (size_t i = 0; i < workerCount; ++i)
            {
                stdexec::spawn(detail::runAllWorker<T>(&context)
                        | stdexec::upon_error(detail::TerminateOnError{}), //< Unreachable.
                    scope.get_token());
            }
        }
        catch (...)
        {
            // Spawning allocates: stop the workers spawned already, join, then rethrow.
            context.storeError(std::current_exception());
        }

        co_await scope.join();
    }

    // Once stopped, results and errors are discarded, as a CallbackSender discards them: no code
    // after the co_await runs, catch blocks included.
    if (outerToken.stop_requested())
        co_await stdexec::just_stopped();

    if (context.firstError)
        std::rethrow_exception(context.firstError);

    std::vector<T> results;
    results.reserve(count);
    for (auto& result: context.results)
    {
        if (!result) //< Cancelled.
            co_await stdexec::just_stopped();

        results.push_back(std::move(*result));
    }

    co_return results;
}

} // namespace nx::coro
