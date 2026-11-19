// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <atomic>
#include <future>
#include <memory>
#include <utility>

#include <gtest/gtest.h>

#include <nx/network/aio/aio_scheduler.h>
#include <nx/network/aio/aio_service.h>
#include <nx/network/socket_global.h>
#include <nx/utils/coro/task.h>

namespace nx::network::aio::test {

namespace ex = stdexec;

/**
 * Verifies AioScheduler (a specific AIO thread) and AioServiceScheduler (a random AIO thread
 * of an AIOService), and demonstrates how they compose with nx::coro::Task and each other.
 */
class AioSchedulerTest: public ::testing::Test
{
public:
    static AIOService& aioService() { return SocketGlobals::aioService(); }

    static AbstractAioThread* currentAioThread() { return aioService().getCurrentAioThread(); }
};

TEST_F(AioSchedulerTest, scheduleHopsToTheGivenAioThread)
{
    AbstractAioThread* const aioThread = aioService().getRandomAioThread();

    AbstractAioThread* completedOn = nullptr;
    ex::sync_wait(ex::schedule(AioScheduler(aioThread))
        | ex::then([&]() noexcept { completedOn = currentAioThread(); }));

    ASSERT_EQ(aioThread, completedOn);
}

TEST_F(AioSchedulerTest, advertisesCompletionScheduler)
{
    const AioScheduler sched(aioService().getRandomAioThread());

    ASSERT_TRUE(
        ex::get_completion_scheduler<ex::set_value_t>(ex::get_env(ex::schedule(sched))) == sched);
}

TEST_F(AioSchedulerTest, taskResumesOnTheGivenAioThread)
{
    AbstractAioThread* const aioThread = aioService().getRandomAioThread();

    const auto task = [aioThread]() -> nx::coro::Task<bool>
    {
        co_await ex::schedule(AioScheduler(aioThread));

        co_return currentAioThread() == aioThread;
    };

    const auto [onExpectedThread] = ex::sync_wait(task()).value();
    ASSERT_TRUE(onExpectedThread);
}

TEST_F(AioSchedulerTest, preCancelledTokenSkipsTheHop)
{
    std::atomic<bool> hopCompleted{false};

    const auto stopSource = std::make_shared<nx::coro::StopSource>();
    stopSource->request_stop();

    nx::coro::TaskScope scope;
    scope.spawn(
        [](std::atomic<bool>* hopCompleted) -> nx::coro::Task<>
        {
            co_await ex::schedule(AioScheduler(aioService().getRandomAioThread()));

            *hopCompleted = true;
        }(&hopCompleted),
        stopSource);

    stdexec::sync_wait(scope.join());

    ASSERT_FALSE(hopCompleted);
}

TEST_F(AioSchedulerTest, stopWhileQueuedDeliversStopped)
{
    AbstractAioThread* const aioThread = aioService().getRandomAioThread();

    // Occupy the AIO thread so the scheduled hop stays queued behind the blocker.
    std::promise<void> blockerStarted;
    std::promise<void> unblock;
    aioThread->post(nullptr,
        [&]()
        {
            blockerStarted.set_value();
            unblock.get_future().wait();
        });
    blockerStarted.get_future().wait();

    std::atomic<bool> hopCompleted{false};

    const auto stopSource = std::make_shared<nx::coro::StopSource>();

    nx::coro::TaskScope scope;
    scope.spawn(
        [](AbstractAioThread* aioThread, std::atomic<bool>* hopCompleted) -> nx::coro::Task<>
        {
            co_await ex::schedule(AioScheduler(aioThread));

            *hopCompleted = true;
        }(aioThread, &hopCompleted),
        stopSource);

    // The hop is queued; the stop token is re-checked when it executes, so the cancellation
    // wins even though it was requested after the post.
    stopSource->request_stop();
    unblock.set_value();

    stdexec::sync_wait(scope.join());

    ASSERT_FALSE(hopCompleted);
}

TEST_F(AioSchedulerTest, serviceSchedulerHopsToSomeServiceThread)
{
    AbstractAioThread* completedOn = nullptr;
    ex::sync_wait(ex::schedule(AioServiceScheduler(&aioService()))
        | ex::then([&]() noexcept { completedOn = currentAioThread(); }));

    // getCurrentAioThread() returns non-null only when running on one of the service's
    // AIO threads.
    ASSERT_NE(nullptr, completedOn);
}

TEST_F(AioSchedulerTest, serviceSchedulerAdvertisesItselfAsCompletionScheduler)
{
    const AioServiceScheduler sched(&aioService());

    // The invariant this wrapper exists for: even though the sender delegates all work to an
    // AioScheduler chosen at schedule() time, the advertised completion scheduler must compare
    // equal to the originating scheduler.
    ASSERT_TRUE(
        ex::get_completion_scheduler<ex::set_value_t>(ex::get_env(ex::schedule(sched))) == sched);
}

TEST_F(AioSchedulerTest, continuesOnComposesSchedulers)
{
    AbstractAioThread* const specificThread = aioService().getRandomAioThread();

    AbstractAioThread* startedOn = nullptr;
    AbstractAioThread* continuedOn = nullptr;

    auto work = ex::schedule(AioServiceScheduler(&aioService()))
        | ex::then([&]() noexcept { startedOn = currentAioThread(); })
        | ex::continues_on(AioScheduler(specificThread))
        | ex::then([&]() noexcept { continuedOn = currentAioThread(); });

    ex::sync_wait(std::move(work));

    ASSERT_NE(nullptr, startedOn);
    ASSERT_EQ(specificThread, continuedOn);
}

TEST_F(AioSchedulerTest, taskHopsBetweenAioThreads)
{
    AbstractAioThread* const threadA = aioService().getRandomAioThread();
    AbstractAioThread* threadB = nullptr;

    // Find a different thread; skip the test on single-threaded AIO configurations.
    for (int i = 0; i < 100 && !threadB; ++i)
    {
        if (auto* candidate = aioService().getRandomAioThread(); candidate != threadA)
            threadB = candidate;
    }
    if (!threadB)
        GTEST_SKIP() << "AIO service has a single thread";

    const auto task = [threadA, threadB]() -> nx::coro::Task<std::pair<bool, bool>>
    {
        co_await ex::schedule(AioScheduler(threadA));
        const bool onA = currentAioThread() == threadA;

        co_await ex::schedule(AioScheduler(threadB));
        const bool onB = currentAioThread() == threadB;

        co_return {onA, onB};
    };

    const auto [result] = ex::sync_wait(task()).value();
    const auto [onA, onB] = result;
    ASSERT_TRUE(onA);
    ASSERT_TRUE(onB);
}

} // namespace nx::network::aio::test
