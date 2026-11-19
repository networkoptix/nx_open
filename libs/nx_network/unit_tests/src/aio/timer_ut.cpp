// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include <gtest/gtest.h>

#include <nx/network/aio/timer.h>
#include <nx/network/test_support/probed_handler.h>
#include <nx/utils/scope_guard.h>
#include <nx/utils/thread/sync_queue.h>

namespace nx::network::aio::test {

class AioTimer:
    public ::testing::Test
{
public:
    AioTimer()
    {
        m_timer = std::make_unique<aio::Timer>();
    }

    ~AioTimer()
    {
        if (m_timer)
        {
            m_timer->pleaseStopSync();
            m_timer.reset();
        }
    }

protected:
    std::unique_ptr<aio::Timer> m_timer;

    void startTimerFor(
        std::chrono::milliseconds timeout,
        nx::MoveOnlyFunc<void()> customHandler = nullptr)
    {
        m_timer->start(
            timeout,
            [this, customHandler = std::move(customHandler)]
            {
                if (customHandler)
                    customHandler();
                m_timerEvents.push(/*dummy*/ 0);
            });
    }

    void cancelTimer()
    {
        m_timer->cancelSync();
    }

    void assertTimerEventRaised()
    {
        m_timerEvents.pop();
    }

    void assertTimerEventNotRaised(std::chrono::milliseconds timeToWait)
    {
        ASSERT_FALSE(m_timerEvents.pop(timeToWait));
    }

private:
    nx::utils::SyncQueue<int /*dummy*/> m_timerEvents;
};

TEST_F(AioTimer, handler_gets_called)
{
    startTimerFor(std::chrono::milliseconds(12));
    assertTimerEventRaised();
}

TEST_F(AioTimer, zero_timeout)
{
    startTimerFor(std::chrono::milliseconds::zero());
    assertTimerEventRaised();
}

TEST_F(AioTimer, destroying_in_timeout_handler)
{
    startTimerFor(
        std::chrono::milliseconds::zero(),
        [this](){ m_timer.reset(); });
    assertTimerEventRaised();
}

TEST_F(AioTimer, cancel_timer_does_not_cancel_posted_calls)
{
    std::promise<void> postInvokedPromise;

    m_timer->start(
        std::chrono::seconds::zero(),
        [this, &postInvokedPromise]()
        {
            m_timer->post([&postInvokedPromise]() { postInvokedPromise.set_value(); });
            m_timer->cancelSync();
        });
    postInvokedPromise.get_future().wait();
}

TEST_F(AioTimer, modify_timeout)
{
    startTimerFor(std::chrono::hours(24));
    startTimerFor(std::chrono::milliseconds(1));

    assertTimerEventRaised();
}

TEST_F(AioTimer, modified_timer_is_invoked_only_once)
{
    const auto timeout = std::chrono::milliseconds(1);

    m_timer->executeInAioThreadSync(
        [this, timeout]()
        {
            startTimerFor(timeout);
            startTimerFor(timeout*2);
        });

    assertTimerEventRaised();

    assertTimerEventNotRaised(timeout*10);
}

TEST_F(AioTimer, cancelled_timer_is_not_raised)
{
    const auto timeout = std::chrono::milliseconds(1);

    m_timer->executeInAioThreadSync(
        [this, timeout]()
        {
            startTimerFor(timeout);
            cancelTimer();
        });

    assertTimerEventNotRaised(timeout*10);
}

TEST(AioTimerCompletionGuarantee, cancelled_handler_is_destroyed_and_never_called)
{
    Timer timer;
    const auto probe = std::make_shared<nx::network::test::HandlerProbe>();

    int destroyedByCancel = 0;
    timer.executeInAioThreadSync(
        [&]()
        {
            timer.start(std::chrono::milliseconds(1), nx::network::test::ProbedHandler<>(probe));
            timer.cancelSync();
            destroyedByCancel = probe->destroyedUncalled.load();
        });

    // A timer registered after the cancelled one fires later: the cancelled one did not.
    std::atomic<bool> fired = false;
    timer.start(std::chrono::milliseconds(5), [&fired]() { fired = true; });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!fired && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    ASSERT_TRUE(fired);
    timer.pleaseStopSync();

    EXPECT_EQ(0, probe->calls.load());
    EXPECT_EQ(1, destroyedByCancel);
}

} // namespace nx::network::aio::test
