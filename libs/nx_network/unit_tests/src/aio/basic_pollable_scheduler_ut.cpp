// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <new>
#include <optional>
#include <utility>

#include <gtest/gtest.h>

#include <nx/network/aio/basic_pollable.h>
#include <nx/network/aio/basic_pollable_scheduler.h>
#include <nx/utils/coro/task.h>
#include <nx/utils/move_only_func.h>
#include <nx/utils/scope_guard.h>

namespace nx::network::aio::test {

namespace ex = stdexec;

/**
 * Verifies BasicPollableScheduler and demonstrates how it composes with nx::coro::Task:
 * hopping a coroutine onto a pollable's AIO thread, running nested tasks there, combining
 * AIO-bound and plain tasks, detached work via TaskScope, and cancellation.
 */
class BasicPollableSchedulerTest: public ::testing::Test
{
public:
    ~BasicPollableSchedulerTest() { m_pollable.pleaseStopSync(); }

    BasicPollable& pollable() { return m_pollable; }

    BasicPollableScheduler scheduler() { return BasicPollableScheduler(&m_pollable); }

    /** Returns once the calls queued to the AIO thread so far have run. */
    void waitForTheQueuedCalls()
    {
        std::promise<void> ran;
        m_pollable.post([&ran]() { ran.set_value(); });
        ran.get_future().wait();
    }

private:
    BasicPollable m_pollable;
};

TEST_F(BasicPollableSchedulerTest, scheduleHopsToTheAioThread)
{
    bool inAioThread = false;

    ex::sync_wait(ex::schedule(scheduler())
        | ex::then([&]() noexcept { inAioThread = pollable().isInSelfAioThread(); }));

    ASSERT_TRUE(inAioThread);
}

TEST_F(BasicPollableSchedulerTest, advertisesCompletionScheduler)
{
    const auto sched = scheduler();

    ASSERT_TRUE(
        ex::get_completion_scheduler<ex::set_value_t>(ex::get_env(ex::schedule(sched))) == sched);
}

TEST_F(BasicPollableSchedulerTest, taskResumesOnTheAioThread)
{
    const auto task = [this]() -> nx::coro::Task<bool>
    {
        co_await ex::schedule(scheduler());

        co_return pollable().isInSelfAioThread();
    };

    const auto [inAioThread] = ex::sync_wait(task()).value();
    ASSERT_TRUE(inAioThread);
}

TEST_F(BasicPollableSchedulerTest, nestedTasksComposeAcrossThreads)
{
    const auto fetchData = []() -> nx::coro::Task<int>
    {
        co_return 42;
    };

    const auto task = [&, this]() -> nx::coro::Task<int>
    {
        co_await ex::schedule(scheduler());

        const int value = co_await fetchData(); //< The nested task runs on the AIO thread.
        EXPECT_TRUE(pollable().isInSelfAioThread());

        co_return value;
    };

    const auto [value] = ex::sync_wait(task()).value();
    ASSERT_EQ(42, value);
}

TEST_F(BasicPollableSchedulerTest, senderPipelineWithTask)
{
    const auto fetchData = []() -> nx::coro::Task<int>
    {
        co_return 42;
    };

    auto work = ex::schedule(scheduler()) | ex::let_value([&]() { return fetchData(); })
        | ex::then([](int value) noexcept { return value + 1; });

    const auto [value] = ex::sync_wait(std::move(work)).value();
    ASSERT_EQ(43, value);
}

TEST_F(BasicPollableSchedulerTest, whenAllCombinesAioAndPlainTasks)
{
    const auto aioTask = [this]() -> nx::coro::Task<bool>
    {
        co_await ex::schedule(scheduler());
        co_return pollable().isInSelfAioThread();
    };

    const auto plainTask = []() -> nx::coro::Task<int>
    {
        co_return 7;
    };

    const auto task = [&]() -> nx::coro::Task<std::pair<bool, int>>
    {
        auto [inAioThread, value] = co_await stdexec::when_all(aioTask(), plainTask());
        co_return {inAioThread, value};
    };

    const auto [result] = ex::sync_wait(task()).value();
    const auto [inAioThread, value] = result;
    ASSERT_TRUE(inAioThread);
    ASSERT_EQ(7, value);
}

TEST_F(BasicPollableSchedulerTest, detachedTaskCompletesOnTheAioThread)
{
    std::promise<bool> done;

    nx::coro::TaskScope scope;
    scope.spawn(
        [](BasicPollableSchedulerTest* self, std::promise<bool>* done) -> nx::coro::Task<>
        {
            co_await ex::schedule(BasicPollableScheduler(&self->pollable()));

            done->set_value(self->pollable().isInSelfAioThread());
        }(this, &done));

    ASSERT_TRUE(done.get_future().get());

    stdexec::sync_wait(scope.join());
}

TEST_F(BasicPollableSchedulerTest, preCancelledTokenSkipsTheHop)
{
    std::atomic<bool> hopCompleted{false};

    const auto stopSource = std::make_shared<nx::coro::StopSource>();
    stopSource->request_stop();

    nx::coro::TaskScope scope;
    scope.spawn(
        [](BasicPollableSchedulerTest* self, std::atomic<bool>* hopCompleted) -> nx::coro::Task<>
        {
            co_await ex::schedule(BasicPollableScheduler(&self->pollable()));

            *hopCompleted = true;
        }(this, &hopCompleted),
        stopSource);

    // The hop operation observes the already-triggered stop token at start and completes with
    // set_stopped without ever posting to the AIO thread; the coroutine unwinds.
    stdexec::sync_wait(scope.join());

    ASSERT_FALSE(hopCompleted);
}

TEST_F(BasicPollableSchedulerTest, purgedHopCompletesStopped)
{
    std::promise<void> purgeReady;
    std::promise<void> doPurge;

    // The purge runs in the call the hop is queued behind, so it removes the hop before it can
    // run.
    pollable().post(
        [&]()
        {
            purgeReady.set_value();
            doPurge.get_future().wait();
            pollable().cancelPostedCallsSync();
        });
    purgeReady.get_future().wait();

    std::atomic<bool> hopCompleted{false};

    nx::coro::TaskScope scope;
    scope.spawn(
        [](BasicPollableSchedulerTest* self, std::atomic<bool>* hopCompleted) -> nx::coro::Task<>
        {
            co_await ex::schedule(BasicPollableScheduler(&self->pollable()));

            *hopCompleted = true;
        }(this, &hopCompleted));

    doPurge.set_value(); //< Purges the queued hop: its destructor delivers set_stopped.

    // Without the completion-on-purge guarantee this would hang forever: the purged hop
    // would leave the operation pending with no completion path.
    stdexec::sync_wait(scope.join());

    ASSERT_FALSE(hopCompleted);
}

TEST_F(BasicPollableSchedulerTest, closeCancelsSpawnedWork)
{
    std::atomic<int> hopsCompleted{0};

    {
        nx::coro::TaskScope scope;

        // An endless AIO-thread loop, cancelled by the scope destructor.
        scope.spawn(
            [](BasicPollableSchedulerTest* self,
                std::atomic<int>* hopsCompleted) -> nx::coro::Task<>
            {
                for (;;)
                {
                    co_await ex::schedule(BasicPollableScheduler(&self->pollable()));
                    ++*hopsCompleted;
                }
            }(this, &hopsCompleted));
    } //< Stops an infinite loop: the pending hop completes stopped when it runs.

    // A hop that passed its stop check before the close may still count; any hop running after a
    // call queued now sees the stop.
    waitForTheQueuedCalls();
    const int hopsAfterShutdown = hopsCompleted;

    waitForTheQueuedCalls();
    ASSERT_EQ(hopsAfterShutdown, hopsCompleted);
}

TEST_F(BasicPollableSchedulerTest, cancellingOneOperationDoesNotAffectAnother)
{
    // Occupy the AIO thread so both hops stay queued while we cancel one of them.
    std::promise<void> blockerStarted;
    std::promise<void> unblock;
    pollable().post(
        [&]()
        {
            blockerStarted.set_value();
            unblock.get_future().wait();
        });
    blockerStarted.get_future().wait();

    std::atomic<bool> cancelledHopCompleted{false};
    std::promise<bool> survivorDone;

    const auto hopTask =
        [](BasicPollableSchedulerTest* self, std::atomic<bool>* completed) -> nx::coro::Task<>
    {
        co_await ex::schedule(BasicPollableScheduler(&self->pollable()));

        *completed = true;
    };

    const auto cancelledOpStop = std::make_shared<nx::coro::StopSource>();

    nx::coro::TaskScope scope;

    // Both operations are queued behind the blocker on the same pollable.
    scope.spawn(hopTask(this, &cancelledHopCompleted), cancelledOpStop);
    scope.spawn(
        [](BasicPollableSchedulerTest* self, std::promise<bool>* done) -> nx::coro::Task<>
        {
            co_await ex::schedule(BasicPollableScheduler(&self->pollable()));

            done->set_value(self->pollable().isInSelfAioThread());
        }(this, &survivorDone));

    // Cancel the first operation while both hops are queued: the second one must be
    // completely unaffected.
    cancelledOpStop->request_stop();
    unblock.set_value();

    ASSERT_TRUE(survivorDone.get_future().get());

    stdexec::sync_wait(scope.join());

    ASSERT_FALSE(cancelledHopCompleted);
}

TEST_F(BasicPollableSchedulerTest, scopeDestroyedOnTheAioThreadStopsAHopQueuedThere)
{
    // The hop is queued behind the call that destroys the scope on the same AIO thread.
    auto scope = std::make_unique<nx::coro::TaskScope>();
    std::promise<void> blockerStarted;
    std::promise<void> proceed;
    std::promise<void> destroyed;
    pollable().post(
        [&]()
        {
            blockerStarted.set_value();
            proceed.get_future().wait();
            scope.reset();
            destroyed.set_value();
        });
    blockerStarted.get_future().wait();

    std::atomic<bool> hopCompleted = false;
    std::atomic<bool> unwound = false;
    scope->spawn(
        [](BasicPollableScheduler scheduler,
            std::atomic<bool>* hopCompleted,
            std::atomic<bool>* unwound) -> nx::coro::Task<>
        {
            const auto guard = nx::utils::makeScopeGuard([unwound]() { *unwound = true; });
            co_await ex::schedule(scheduler);
            *hopCompleted = true;
        }(scheduler(), &hopCompleted, &unwound));
    proceed.set_value();

    ASSERT_EQ(
        std::future_status::ready, destroyed.get_future().wait_for(std::chrono::seconds(10)));
    waitForTheQueuedCalls(); //< The hop has run.
    ASSERT_TRUE(unwound);
    ASSERT_FALSE(hopCompleted); //< Completed with set_stopped.
}

TEST_F(BasicPollableSchedulerTest, scopeMayBeDestroyedByItsOwnTaskAfterAHop)
{
    auto scope = std::make_unique<nx::coro::TaskScope>();
    std::promise<bool> done;
    scope->spawn(
        [](BasicPollableScheduler scheduler,
            std::unique_ptr<nx::coro::TaskScope>* scope,
            std::promise<bool>* done) -> nx::coro::Task<>
        {
            co_await ex::schedule(scheduler);
            scope->reset(); //< Returns at once: the task finishes after it.
            done->set_value(true);
        }(scheduler(), &scope, &done));

    auto future = done.get_future();
    ASSERT_EQ(std::future_status::ready, future.wait_for(std::chrono::seconds(10)));
    waitForTheQueuedCalls(); //< The task's last step, which uses `done`, has returned.
    ASSERT_TRUE(future.get());
}

namespace {

/** Throws as a failed allocation in post() would: before it takes the call, or after. */
template<bool kTakesTheCall>
struct FailingPost
{
    template<typename Call>
    void operator()(BasicPollable* /*pollable*/, Call&& call) const
    {
        std::optional<nx::MoveOnlyFunc<void()>> taken;
        if constexpr (kTakesTheCall)
            taken.emplace(std::forward<Call>(call));
        throw std::bad_alloc();
    }
};

template<bool kTakesTheCall>
bool hopWithFailingPostSucceeds(BasicPollable* pollable)
{
    using Scheduler = detail::PostingScheduler<BasicPollable, FailingPost<kTakesTheCall>>;
    const auto task = [](Scheduler scheduler) -> nx::coro::Task<>
    {
        co_await ex::schedule(scheduler);
    };
    return ex::sync_wait(task(Scheduler(pollable))).has_value();
}

} // namespace

TEST_F(BasicPollableSchedulerTest, failedPostCompletesStopped)
{
    ASSERT_FALSE(hopWithFailingPostSucceeds</*kTakesTheCall*/ false>(&pollable()));
    ASSERT_FALSE(hopWithFailingPostSucceeds</*kTakesTheCall*/ true>(&pollable()));
}

} // namespace nx::network::aio::test
