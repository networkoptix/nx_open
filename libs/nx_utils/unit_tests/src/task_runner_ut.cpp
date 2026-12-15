// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>

#include <gtest/gtest.h>

#include <nx/utils/composite_active_object.h>
#include <nx/utils/task_runner.h>

namespace nx::utils::test {

namespace {

static constexpr auto kTaskTimeout = std::chrono::seconds(10);

class TaskCounter
{
public:
    void onTaskRun()
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        ++m_count;
        m_condition.notify_all();
    }

    /** @return False on timeout. */
    bool waitFor(int count)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        return m_condition.wait_for(
            lock, kTaskTimeout, [this, count] { return m_count >= count; });
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_condition;
    int m_count = 0;
};

} // namespace

TEST(TaskRunner, runs_tasks_while_active)
{
    TaskCounter counter;
    TaskRunner taskRunner(/*threadsNumber*/ 2);
    taskRunner.activateObject();

    taskRunner.runTask([&counter] { counter.onTaskRun(); });
    ASSERT_TRUE(counter.waitFor(1));

    taskRunner.deactivateObject();
    taskRunner.waitObject();
}

TEST(TaskRunner, runs_tasks_after_being_reactivated)
{
    TaskCounter counter;
    TaskRunner taskRunner(/*threadsNumber*/ 2);

    taskRunner.activateObject();
    taskRunner.runTask([&counter] { counter.onTaskRun(); });
    ASSERT_TRUE(counter.waitFor(1));

    taskRunner.deactivateObject();
    taskRunner.waitObject();

    // The deactivation stops the underlying io_context, which has to be restarted for the next
    // run() to process anything. Without that, the tasks posted below are queued forever and
    // whoever waits for their completion hangs.
    taskRunner.activateObject();
    taskRunner.runTask([&counter] { counter.onTaskRun(); });
    ASSERT_TRUE(counter.waitFor(2));

    taskRunner.deactivateObject();
    taskRunner.waitObject();
}

TEST(TaskRunner, runs_tasks_when_added_to_an_inactive_composite)
{
    // This reproduces what the users of TaskRunner actually do: an object which activates its own
    // TaskRunner in the constructor is then handed over to an outer CompositeActiveObject which
    // is not active yet. addChildObject() deactivates such a child and the subsequent
    // activateObject() of the composite activates it again - so the whole chain must survive a
    // deactivation/activation cycle.
    TaskCounter counter;
    const auto taskRunner = std::make_shared<TaskRunner>(/*threadsNumber*/ 2);
    taskRunner->activateObject();

    auto composite = std::make_unique<CompositeActiveObject>();
    composite->addChildObject(taskRunner);
    composite->activateObject();

    taskRunner->runTask([&counter] { counter.onTaskRun(); });
    ASSERT_TRUE(counter.waitFor(1));

    composite->deactivateObject();
    composite->waitObject();
}

} // namespace nx::utils::test
