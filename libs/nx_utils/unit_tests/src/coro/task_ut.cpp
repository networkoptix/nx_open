// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <QtCore/QCoreApplication>
#include <QtCore/QDeadlineTimer>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QThread>

#include <nx/utils/async_handler_executor.h>
#include <nx/utils/coro/run_all.h>
#include <nx/utils/coro/task_utils.h>
#include <nx/utils/nx_utils_ini.h>
#include <nx/utils/scope_guard.h>
#include <nx/utils/test_support/run_test.h>
#include <nx/utils/thread/thread.h>

#include "failing_allocation.h"

namespace nx::coro::test {

namespace ex = stdexec;
using namespace std::chrono_literals; //< Not in a function: MSVC misses it in generic lambdas.

namespace {

template<typename Condition>
    requires std::is_invocable_r_v<bool, Condition&>
bool waitFor(Condition condition, std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!condition() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    return condition();
}

bool waitFor(const std::atomic<bool>& flag, std::chrono::milliseconds timeout)
{
    return waitFor([&flag]() { return flag.load(); }, timeout);
}

/** Closes the scope and waits for its tasks, on a thread none of them needs. */
void closeAndWait(TaskScope& scope)
{
    stdexec::sync_wait(scope.join());
}

} // namespace

class TaskTest: public ::testing::Test
{
public:
    using Messages = std::vector<std::string>;
    using Func = std::function<void(std::string)>;

    struct DelayedCallback
    {
        Func callback;
        std::string arg;
    };

    std::deque<DelayedCallback> delayedCallbacks;

    void asyncCall(const std::string& arg, Func callback)
    {
        delayedCallbacks.push_back({.callback = std::move(callback), .arg = arg});
    }

    void triggerAsyncCall()
    {
        if (delayedCallbacks.empty())
            return;

        auto current = *delayedCallbacks.begin();
        delayedCallbacks.pop_front();
        current.callback(current.arg);
    }

    void dropAsyncCall()
    {
        if (delayedCallbacks.empty())
            return;

        delayedCallbacks.pop_front();
    }

    // Sender completing with "result from <arg>" when the queued callback is triggered, or with
    // set_stopped when cancelled externally or when triggered with arg == "cancel" (models an
    // operation cancelled by the callee). A late trigger after cancellation only logs.
    auto wrapAsyncCall(const std::string& arg)
    {
        return makeCallbackSender<std::string>(
            [this, arg](const auto& completer)
            {
                m_messages.emplace_back("suspend " + arg);
                asyncCall(arg,
                    [this, completer](const std::string& arg)
                    {
                        m_messages.emplace_back("callback " + arg);
                        if (arg == "cancel")
                            completer.setStopped();
                        else
                            completer("result from " + arg);
                    });
            });
    }

    Messages m_messages;
    std::function<void()> m_pending;

    struct Scope
    {
        Scope(const std::string& name, TaskTest* test)
            :
            m_name(name),
            m_test(test)
        {
            m_test->m_messages.push_back("scope begin " + m_name);
        }

        ~Scope()
        {
            m_test->m_messages.push_back("scope end " + m_name);
        }

        std::string m_name;
        TaskTest* m_test;
    };
};

TEST_F(TaskTest, simpleContinuation)
{
    int result = 0;

    const auto getOne =
        []() -> Task<int>
        {
            co_return 1;
        };

    const auto test =
        [&]() -> Task<>
        {
            result = co_await getOne();
        };

    TaskScope scope;
    scope.spawn(test());

    // Nothing suspends: the whole continuation chain must have completed synchronously
    // within spawn().
    EXPECT_EQ(1, result);
}

TEST_F(TaskTest, syncWaitReturnsValue)
{
    const auto getOne = []() -> Task<int>
    {
        co_return 1;
    };

    const auto [result] = ex::sync_wait(getOne()).value();
    EXPECT_EQ(1, result);
}

TEST_F(TaskTest, taskDestroyedWithoutRunning)
{
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};
        co_await wrapAsyncCall("A");
    };

    {
        auto task = test();
    } //< The task is lazy: destroying it without starting must not run any of its body.

    EXPECT_TRUE(m_messages.empty());
}

TEST_F(TaskTest, scopeOwnsSpawnedFrame)
{
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        m_messages.push_back(co_await wrapAsyncCall("A"));
    };

    {
        TaskScope scope;
        scope.spawn(test());

        static const Messages kSuspended{
            "scope begin test",
            "suspend A",
        };
        ASSERT_EQ(kSuspended, m_messages);
    } //< The suspended frame is owned by the scope and destroyed with it.

    static const Messages kFull{
        "scope begin test",
        "suspend A",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, multipleAwait)
{
    const auto foo =
        [&](const std::string a) -> Task<std::string>
        {
            Scope s{"foo", this};

            std::string val = co_await wrapAsyncCall(a);
            std::string val2 = co_await wrapAsyncCall("B");

            co_return val + "+" + val2;
        };

    const auto test =
        [&]() -> Task<>
        {
            Scope s{"test", this};

            m_messages.push_back(co_await foo("A"));
        };

    TaskScope scope;

    ASSERT_TRUE(m_messages.empty());

    scope.spawn(test());

    static const Messages kBeforeA{
        "scope begin test",
        "scope begin foo",
        "suspend A",
    };
    ASSERT_EQ(kBeforeA, m_messages);

    triggerAsyncCall(); //< callback A

    static const Messages kAfterB{
        "scope begin test",
        "scope begin foo",
        "suspend A",
        "callback A",
        "suspend B",
    };
    ASSERT_EQ(kAfterB, m_messages);

    triggerAsyncCall(); //< callback B

    static const Messages kFull{
        "scope begin test",
        "scope begin foo",
        "suspend A",
        "callback A",
        "suspend B",
        "callback B",
        "scope end foo",
        "result from A+result from B",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, closeUnwindsTasksOfItsThreadInline)
{
    const auto foo =
        [&](const std::string a) -> Task<std::string>
        {
            Scope s{"foo", this};

            std::string val = co_await wrapAsyncCall(a);
            std::string val2 = co_await wrapAsyncCall("B");

            co_return val + "+" + val2;
        };

    const auto test =
        [&]() -> Task<>
        {
            Scope s{"test", this};
            m_messages.push_back(co_await foo("A"));
        };

    {
        TaskScope scope;
        scope.spawn(test());

        triggerAsyncCall(); //< callback A

        static const Messages kAfterA{
            "scope begin test",
            "scope begin foo",
            "suspend A",
            "callback A",
            "suspend B",
        };
        ASSERT_EQ(kAfterA, m_messages);
    } //< No callback B: the scope destructor cancels, unwinding the frames inline.

    static const Messages kFull{
        "scope begin test",
        "scope begin foo",
        "suspend A",
        "callback A",
        "suspend B",
        "scope end foo",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);

    // The dropped callback B is still in the queue; triggering it only logs.
    triggerAsyncCall();

    static const Messages kAfterLateCallback{
        "scope begin test",
        "scope begin foo",
        "suspend A",
        "callback A",
        "suspend B",
        "scope end foo",
        "scope end test",
        "callback B",
    };
    ASSERT_EQ(kAfterLateCallback, m_messages);
}

TEST_F(TaskTest, exceptionInDetachedTaskTerminates)
{
    const auto foo =
        [&](const std::string a) -> Task<std::string>
        {
            Scope s{"foo", this};

            std::string val = co_await wrapAsyncCall(a);
            if (!val.empty())
                throw std::invalid_argument("exception with " + val);

            std::string val2 = co_await wrapAsyncCall("B");

            co_return val + "+" + val2;
        };

    const auto test =
        [&]() -> Task<>
        {
            Scope s{"test", this};
            m_messages.push_back(co_await foo("A"));
        };

    {
        TaskScope scope;
        scope.spawn(test());

        static const Messages kBeforeA{
            "scope begin test",
            "scope begin foo",
            "suspend A",
        };
        ASSERT_EQ(kBeforeA, m_messages);

        // The death-test child resumes the coroutine: the exception propagates from foo into
        // test (which does not catch it), escapes the detached task and terminates the process.
        ASSERT_DEATH(triggerAsyncCall(), "");
    } //< In the parent process the callback was never invoked and both frames are still
      //< suspended. The scope destructor must destroy them cleanly, innermost first
      //< (frame-local destructors run).

    static const Messages kUnwound{
        "scope begin test",
        "scope begin foo",
        "suspend A",
        "scope end foo",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);

    // Callback A is still queued; triggering it after the cancellation only logs.
    triggerAsyncCall();

    static const Messages kAfterLateCallback{
        "scope begin test",
        "scope begin foo",
        "suspend A",
        "scope end foo",
        "scope end test",
        "callback A",
    };
    ASSERT_EQ(kAfterLateCallback, m_messages);
}

TEST_F(TaskTest, catchExceptionFromCoAwait)
{
    const auto foo =
        [&](const std::string a) -> Task<std::string>
        {
            Scope s{"foo", this};

            throw std::invalid_argument("exception");

            co_return co_await wrapAsyncCall(a);
        };

    const auto test =
        [&]() -> Task<>
        {
            Scope s{"test", this};

            try
            {
                m_messages.push_back(co_await foo("A"));
            }
            catch (const std::invalid_argument& e)
            {
                m_messages.push_back(e.what());
            }
        };

    ex::sync_wait(test());

    static const Messages kFull{
        "scope begin test",
        "scope begin foo",
        "scope end foo",
        "exception",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, detachedTaskOutlivesInitiator)
{
    std::optional<Task<>> task;

    {
        // Pass data as parameters instead of lambda captures: parameters are copied onto the
        // coroutine frame when the frame is created, while captures are only referenced. The
        // legacy idiom of copying captures into locals at the top of the body is not enough
        // for a lazy Task: the body may first run after the closure is already destroyed.
        const auto test = [](TaskTest* self, std::string msg) -> Task<>
        {
            Scope s{"test", self};

            self->m_messages.push_back(co_await self->wrapAsyncCall("a"));
            self->m_messages.push_back(msg);
        };

        task.emplace(test(this, "b"));
    } //< 'test' lambda is destroyed here; the unstarted frame owns its parameters.

    ASSERT_TRUE(m_messages.empty());

    TaskScope scope;
    scope.spawn(std::move(*task)); //< The body first runs after the initiator is gone.

    triggerAsyncCall();

    static const Messages kFull{
        "scope begin test",
        "suspend a",
        "callback a",
        "result from a",
        "b",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, cancelledAwaitUnwindsCoroutines)
{
    const auto foo = [&](const std::string str) -> Task<std::string>
    {
        Scope s{"foo", this};

        m_messages.push_back(co_await wrapAsyncCall(str));

        co_return "unreachable";
    };

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        m_messages.push_back(co_await wrapAsyncCall("a"));
        m_messages.push_back(co_await foo("cancel"));
        m_messages.push_back("unreachable");
    };

    TaskScope scope;
    scope.spawn(test());

    triggerAsyncCall();
    triggerAsyncCall();

    // The cancelled operation completes with set_stopped: both coroutine frames unwind
    // without resuming their bodies and without terminating the detached task.
    static const Messages kFull{
        "scope begin test",
        "suspend a",
        "callback a",
        "result from a",
        "scope begin foo",
        "suspend cancel",
        "callback cancel",
        "scope end foo",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, stopUnwindsNestedTasks)
{
    const auto nested = [&]() -> Task<std::string>
    {
        Scope s{"nested", this};

        co_return co_await wrapAsyncCall("a");
    };

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        m_messages.push_back(co_await nested());
        m_messages.push_back("unreachable");
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kSuspended{
        "scope begin test",
        "scope begin nested",
        "suspend a",
    };
    ASSERT_EQ(kSuspended, m_messages);

    // Cancellation propagates through the nested task chain: both frames unwind inline,
    // without resuming the coroutine bodies.
    scope.close();

    static const Messages kUnwound{
        "scope begin test",
        "scope begin nested",
        "suspend a",
        "scope end nested",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
}

TEST_F(TaskTest, extraStopTokenCancelsSpawnedTask)
{
    const auto test = [&](const std::string arg) -> Task<>
    {
        Scope s{"test " + arg, this};
        co_await wrapAsyncCall(arg);
        m_messages.push_back("unreachable " + arg);
    };

    TaskScope scope;

    // Restartable-work pattern: an extra stop token cancels one generation without affecting
    // the rest of the scope.
    const auto generation = std::make_shared<StopSource>();
    scope.spawn(test("old"), generation);
    scope.spawn(test("new"));

    static const Messages kBothSuspended{
        "scope begin test old",
        "suspend old",
        "scope begin test new",
        "suspend new",
    };
    ASSERT_EQ(kBothSuspended, m_messages);

    generation->request_stop(); //< Unwinds the "old" task inline, "new" is unaffected.

    static const Messages kOldUnwound{
        "scope begin test old",
        "suspend old",
        "scope begin test new",
        "suspend new",
        "scope end test old",
    };
    ASSERT_EQ(kOldUnwound, m_messages);

    dropAsyncCall(); //< Drop the "old" callback.
    triggerAsyncCall(); //< Complete the "new" task.

    static const Messages kFull{
        "scope begin test old",
        "suspend old",
        "scope begin test new",
        "suspend new",
        "scope end test old",
        "callback new",
        "unreachable new", //< Reachable for the "new" task.
        "scope end test new",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, taskBoundToObjectLifetime)
{
    auto object = std::make_unique<QObject>();

    const auto foo = [&](const std::string str) -> Task<std::string>
    {
        Scope s{"foo", this};

        m_messages.push_back(co_await wrapAsyncCall(str));

        co_return "foo result";
    };

    const auto test = [&](std::string msg) -> Task<>
    {
        Scope s{"test", this};

        m_messages.push_back(co_await foo("a"));
        m_messages.push_back(co_await wrapAsyncCall("b"));
        m_messages.push_back(co_await wrapAsyncCall("c"));

        m_messages.push_back(msg);
    };

    // Bind the task lifetime to a QObject.
    const auto objectLifetime = std::make_shared<StopSource>();
    QObject::connect(object.get(), &QObject::destroyed, [&]() { objectLifetime->request_stop(); });

    TaskScope scope;

    ASSERT_TRUE(m_messages.empty());

    scope.spawn(test("d"), objectLifetime);

    static const Messages kBeforeFirstSuspend{
        "scope begin test",
        "scope begin foo",
        "suspend a",
    };
    ASSERT_EQ(kBeforeFirstSuspend, m_messages);

    triggerAsyncCall();

    static const Messages kAfterFirstSuspend{
        "scope begin test",
        "scope begin foo",
        "suspend a",
        "callback a",
        "result from a",
        "scope end foo",
        "foo result",
        "suspend b",
    };
    ASSERT_EQ(kAfterFirstSuspend, m_messages);

    // Destroying the object unwinds the frames inline, right here; the pending callback only
    // logs.
    object.reset();

    triggerAsyncCall();

    static const Messages kFull{
        "scope begin test",
        "scope begin foo",
        "suspend a",
        "callback a",
        "result from a",
        "scope end foo",
        "foo result",
        "suspend b",
        "scope end test",
        "callback b",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, whenPropertyStoppedOnObjectDestruction)
{
    auto object = new QObject();
    object->setObjectName("initial");

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        const QVariant value = co_await whenProperty(object,
            "objectName",
            [](const QVariant& value) { return value.toString() == "expected"; });

        m_messages.push_back(value.toString().toStdString());
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kSuspended{
        "scope begin test",
    };
    ASSERT_EQ(kSuspended, m_messages);

    // Destroying the object completes the property sender with set_stopped: the task unwinds
    // instead of dangling.
    delete object;

    static const Messages kUnwound{
        "scope begin test",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
}

TEST_F(TaskTest, whenPropertyStoppedOnNullObject)
{
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        co_await whenProperty(nullptr, "objectName", [](const QVariant&) { return true; });

        m_messages.push_back("unreachable");
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kUnwound{
        "scope begin test",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
}

TEST_F(TaskTest, whenPropertyCompletesOnChange)
{
    QObject object;
    object.setObjectName("initial");

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        const QVariant value = co_await whenProperty(&object,
            "objectName",
            [](const QVariant& value) { return value.toString() == "expected"; });

        m_messages.push_back(value.toString().toStdString());
    };

    TaskScope scope;
    scope.spawn(test());

    object.setObjectName("other"); //< Condition still not satisfied.

    static const Messages kSuspended{
        "scope begin test",
    };
    ASSERT_EQ(kSuspended, m_messages);

    object.setObjectName("expected");

    static const Messages kFull{
        "scope begin test",
        "expected",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, whenPropertyKeepsItsOwnCopyOfThePropertyName)
{
    QObject object;
    object.setObjectName("value");

    std::optional<QVariant> value;
    TaskScope scope;
    scope.spawn(
        [](QObject* object, std::optional<QVariant>* value) -> Task<>
        {
            auto propertyName = std::make_unique<QByteArray>("objectName");
            auto sender = whenProperty(
                object, propertyName->constData(), [](const QVariant&) { return true; });
            propertyName.reset(); //< `initiate` reads the name only once the sender is awaited.
            *value = co_await std::move(sender);
        }(&object, &value));

    ASSERT_TRUE(value);
    ASSERT_EQ("value", value->toString());
}

TEST_F(TaskTest, WhenAll)
{
    // Result is move-only.
    const auto uniqueptrTask =
        [this]() -> Task<std::unique_ptr<std::string>>
        {
            auto self = this;
            co_await self->wrapAsyncCall("a");
            co_return std::make_unique<std::string>("unique_ptr result");
        };

    struct Value
    {
        Value(std::string value): value(std::move(value)) {}
        std::string value;
    };
    static_assert(!std::is_default_constructible_v<Value>);

    // Result is non-default-constructible.
    const auto valueTask =
        [this]() -> Task<Value>
        {
            auto self = this;
            co_await self->wrapAsyncCall("b");
            co_return Value("value result");
        };

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        auto [uniqueptrValue, strValue] = co_await stdexec::when_all(uniqueptrTask(), valueTask());

        m_messages.push_back(*uniqueptrValue);
        m_messages.push_back(strValue.value);
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kBothSuspended{
        "scope begin test",
        "suspend a",
        "suspend b",
    };
    ASSERT_EQ(kBothSuspended, m_messages);

    triggerAsyncCall();

    static const Messages kGotResultA{
        "scope begin test",
        "suspend a",
        "suspend b",
        "callback a",
    };
    ASSERT_EQ(kGotResultA, m_messages);

    triggerAsyncCall();

    static const Messages kGotBothResults{
        "scope begin test",
        "suspend a",
        "suspend b",
        "callback a",
        "callback b",
        "unique_ptr result",
        "value result",
        "scope end test",
    };
    ASSERT_EQ(kGotBothResults, m_messages);
}

TEST_F(TaskTest, stopUnwindsWhenAllChildren)
{
    const auto child = [&](const std::string arg) -> Task<std::string>
    {
        Scope s{"child " + arg, this};

        co_return co_await wrapAsyncCall(arg);
    };

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        auto [a, b] = co_await stdexec::when_all(child("a"), child("b"));

        m_messages.push_back(a);
        m_messages.push_back(b);
    };

    {
        TaskScope scope;
        scope.spawn(test());

        static const Messages kBothSuspended{
            "scope begin test",
            "scope begin child a",
            "suspend a",
            "scope begin child b",
            "suspend b",
        };
        ASSERT_EQ(kBothSuspended, m_messages);
    } //< Cancellation propagates through when_all into both children: all frames unwind.

    static const Messages kUnwound{
        "scope begin test",
        "scope begin child a",
        "suspend a",
        "scope begin child b",
        "suspend b",
        "scope end child b", //< Stop callbacks run newest first.
        "scope end child a",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
}

TEST_F(TaskTest, RunAll)
{
    std::vector<Task<std::string>> tasks;

    for (const auto& arg: {"a", "b", "c"})
    {
        tasks.push_back(
            [](auto self, std::string arg) -> Task<std::string>
            {
                co_await self->wrapAsyncCall(arg);
                co_return arg + " result";
            }(this, arg));
    }

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        auto results = co_await runAll(std::move(tasks), /*limit*/ 2);

        for (const auto& result: results)
            m_messages.push_back(result);
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kFirst2Suspended{
        "scope begin test",
        "suspend a",
        "suspend b",
    };
    ASSERT_EQ(kFirst2Suspended, m_messages);

    triggerAsyncCall(); //< Run a.

    static const Messages kResumedA{
        "scope begin test",
        "suspend a",
        "suspend b",

        "callback a",
        "suspend c", //< c is started after a has finished.
    };
    ASSERT_EQ(kResumedA, m_messages);

    triggerAsyncCall(); //< Run b.

    static const Messages kResumedB{
        "scope begin test",
        "suspend a",
        "suspend b",
        "callback a",
        "suspend c",

        "callback b",
    };
    ASSERT_EQ(kResumedB, m_messages);

    triggerAsyncCall(); //< Run c, which runs test() to completion.

    static const Messages kFinal{
        "scope begin test",
        "suspend a",
        "suspend b",
        "callback a",
        "suspend c",
        "callback b",

        "callback c",
        "a result",
        "b result",
        "c result",
        "scope end test",
    };
    ASSERT_EQ(kFinal, m_messages);
}

TEST_F(TaskTest, runAllRethrowsAndCancelsSiblings)
{
    std::vector<Task<std::string>> tasks;

    tasks.push_back(
        [](auto self) -> Task<std::string>
        {
            co_await self->wrapAsyncCall("a");
            throw std::invalid_argument("exception from a");

            // Unreachable: MSVC (C4033) does not treat the trailing throw as ending the
            // coroutine, so give it the co_return it insists on.
            co_return "unreachable";
        }(this));

    tasks.push_back(
        [](auto self) -> Task<std::string>
        {
            co_return co_await self->wrapAsyncCall("b");
        }(this));

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        try
        {
            co_await runAll(std::move(tasks));
        }
        catch (const std::invalid_argument& e)
        {
            m_messages.push_back(e.what());
        }
    };

    TaskScope scope;
    scope.spawn(test());

    // The exception from task "a" cancels the still-pending task "b" and is rethrown from
    // runAll after all workers finished.
    triggerAsyncCall(); //< callback a: throws.

    static const Messages kFull{
        "scope begin test",
        "suspend a",
        "suspend b",
        "callback a",
        "exception from a",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, runAllStoppedWhenCancelled)
{
    std::vector<Task<std::string>> tasks;
    tasks.push_back(
        [](auto self) -> Task<std::string>
        {
            co_return co_await self->wrapAsyncCall("a");
        }(this));

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        co_await runAll(std::move(tasks));
        m_messages.push_back("unreachable");
    };

    {
        TaskScope scope;
        scope.spawn(test());

        static const Messages kSuspended{
            "scope begin test",
            "suspend a",
        };
        ASSERT_EQ(kSuspended, m_messages);
    } //< Cancel: the worker unwinds, runAll completes stopped, the outer task unwinds.

    static const Messages kUnwound{
        "scope begin test",
        "suspend a",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
}

TEST_F(TaskTest, runAllRethrowsAllocationFailureWhileSpawning)
{
    // Fails each allocation of runAll() in turn; spawning the second worker is among them.
    for (int allocation = 0;; ++allocation)
    {
        std::vector<Task<int>> tasks;
        for (int i = 0; i < 4; ++i)
            tasks.push_back(
                [](int i) -> Task<int>
                {
                    co_return i;
                }(i));

        failAllocation(allocation);
        try
        {
            ex::sync_wait(runAll(std::move(tasks), 2));
            stopFailingAllocations();
            return; //< No allocation left to fail.
        }
        catch (const std::bad_alloc&)
        {
            stopFailingAllocations();
        }
    }
}

TEST_F(TaskTest, spawnAfterCloseIsNoOp)
{
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};
        co_await wrapAsyncCall("a");
    };

    TaskScope scope;
    scope.close();
    scope.spawn(test());

    EXPECT_TRUE(m_messages.empty());
}

TEST_F(TaskTest, connectAcceptsANoexceptLambda)
{
    QObject sender;
    int calls = 0;

    TaskScope scope;
    scope.connect(&sender,
        &QObject::objectNameChanged,
        &sender,
        [&calls](QString /*name*/) noexcept -> Task<>
        {
            ++calls;
            co_return;
        });
    sender.setObjectName("a");

    ASSERT_EQ(1, calls);
}

TEST_F(TaskTest, connectSpawnsACoroutinePerEmission)
{
    QObject sender;

    TaskScope scope;

    // Capturing `this` is safe: the scope stops the coroutine on destruction, on this thread.
    scope.connect(&sender,
        &QObject::objectNameChanged,
        &sender,
        [this](QString name) -> Task<> //< Signal arguments are taken by value.
        {
            Scope s{"slot " + name.toStdString(), this};

            m_messages.push_back(co_await wrapAsyncCall(name.toStdString()));
        });

    sender.setObjectName("a");

    static const Messages kFirstSuspended{
        "scope begin slot a",
        "suspend a",
    };
    ASSERT_EQ(kFirstSuspended, m_messages);

    // A second emission while the first coroutine is still suspended runs concurrently.
    sender.setObjectName("b");

    static const Messages kBothSuspended{
        "scope begin slot a",
        "suspend a",
        "scope begin slot b",
        "suspend b",
    };
    ASSERT_EQ(kBothSuspended, m_messages);

    triggerAsyncCall();
    triggerAsyncCall();

    static const Messages kFull{
        "scope begin slot a",
        "suspend a",
        "scope begin slot b",
        "suspend b",
        "callback a",
        "result from a",
        "scope end slot a",
        "callback b",
        "result from b",
        "scope end slot b",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, connectedCoroutineOutlivesItsConnection)
{
    QObject sender;
    TaskScope scope;

    const auto connection = scope.connect(&sender,
        &QObject::objectNameChanged,
        &sender,
        [this, label = std::string("slot")](QString name) -> Task<>
        {
            const auto result = co_await wrapAsyncCall(name.toStdString());
            m_messages.push_back(label + " " + result);
        });

    sender.setObjectName("a");
    QObject::disconnect(connection); //< Destroys the slot held by the connection.
    triggerAsyncCall();

    static const Messages kFull{
        "suspend a",
        "callback a",
        "slot result from a",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, connectionEndsWithTheScope)
{
    QObject sender; //< Outlives the scope.
    QMetaObject::Connection connection;
    {
        TaskScope scope;
        connection = scope.connect(&sender,
            &QObject::objectNameChanged,
            &sender,
            [this](QString name) -> Task<>
            {
                m_messages.push_back(name.toStdString());
                co_return;
            });
    }

    sender.setObjectName("a");

    ASSERT_TRUE(m_messages.empty());
    ASSERT_FALSE(QObject::disconnect(connection)); //< Disconnected already.
}

TEST_F(TaskTest, scopeTracksPendingTasks)
{
    const auto test = [&]() -> Task<>
    {
        co_await wrapAsyncCall("a");
    };

    TaskScope scope;
    EXPECT_EQ(0u, scope.pendingTaskCount());

    // Completion via set_value.
    scope.spawn(test());
    EXPECT_EQ(1u, scope.pendingTaskCount());

    triggerAsyncCall();
    EXPECT_EQ(0u, scope.pendingTaskCount());

    // Completion via set_stopped (unwound by close()).
    scope.spawn(test());
    EXPECT_EQ(1u, scope.pendingTaskCount());

    closeAndWait(scope);
    EXPECT_EQ(0u, scope.pendingTaskCount());

    // Spawning after close() is a no-op and is not tracked.
    scope.spawn(test());
    EXPECT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, spawnRacingCloseLeavesNoPendingTask)
{
    // A spawn that the closing scope refuses must not stay listed as pending.
    for (int round = 0; round < 2000; ++round)
    {
        TaskScope scope;
        std::atomic<int> ready = 0;
        const auto startTogether = [&ready]()
        {
            ++ready;
            while (ready < 2)
                std::this_thread::yield();
        };

        std::thread spawner(
            [&]()
            {
                startTogether();
                scope.spawn(
                    []() -> Task<>
                    {
                        co_return;
                    }());
            });
        std::thread stopper(
            [&]()
            {
                startTogether();
                scope.close();
            });
        spawner.join();
        stopper.join();

        ASSERT_EQ(0u, scope.pendingTaskCount()) << "Round " << round;
    }
}

TEST_F(TaskTest, taskMayDestroyItsOwnScope)
{
    std::function<void()> complete;
    bool continued = false;
    auto* scope = new TaskScope();
    scope->spawn(
        [](TaskScope* scope, std::function<void()>* complete, bool* continued) -> Task<>
        {
            co_await makeCallbackSender<>(
                [complete](auto completer)
                {
                    *complete = [completer]()
                    {
                        completer();
                    };
                });
            delete scope; //< Returns at once: the task finishes after it.
            *continued = true;
        }(scope, &complete, &continued));

    complete();

    ASSERT_TRUE(continued);
}

TEST_F(TaskTest, taskMayDestroyItsOwnScopeBeforeItsFirstSuspension)
{
    bool continued = false;
    auto* scope = new TaskScope();
    scope->spawn(
        [](TaskScope* scope, bool* continued) -> Task<>
        {
            delete scope;
            *continued = true;
            co_return;
        }(scope, &continued));

    ASSERT_TRUE(continued);
}

TEST_F(TaskTest, closeKeepsItsArgumentAliveUntilTheTasksFinish)
{
    std::atomic<bool> running = false;
    std::atomic<bool> release = false;
    std::atomic<bool> released = false;
    std::atomic<bool> taskFinishedFirst = false;
    std::atomic<bool> taskFinished = false;
    std::shared_ptr<void> keepAlive(nullptr,
        [&](void*)
        {
            taskFinishedFirst = taskFinished.load();
            released = true;
        });

    TaskScope scope;
    std::thread worker;
    scope.spawn(
        [](std::thread* worker,
            std::atomic<bool>* running,
            std::atomic<bool>* release,
            std::atomic<bool>* taskFinished) -> Task<>
        {
            co_await makeCallbackSender<>([worker](auto completer)
                { *worker = std::thread([completer]() { completer(); }); });

            // A step on another thread, which close() does not wait for.
            *running = true;
            waitFor(*release, 5s);
            *taskFinished = true;
        }(&worker, &running, &release, &taskFinished));
    ASSERT_TRUE(waitFor(running, 5s));

    scope.close(std::move(keepAlive));
    const bool releasedBeforeTheTaskFinished = released;
    release = true;
    worker.join();

    ASSERT_FALSE(releasedBeforeTheTaskFinished);
    ASSERT_TRUE(released);
    ASSERT_TRUE(taskFinishedFirst);
}

TEST_F(TaskTest, slotEmittedOnAnotherThreadRunsOnTheContextThread)
{
    QObject sender;
    QObject context;
    std::thread::id startedOn;
    TaskScope scope;
    scope.connect(&sender,
        &QObject::objectNameChanged,
        &context,
        [&startedOn](QString /*name*/) -> Task<>
        {
            startedOn = std::this_thread::get_id();
            co_return;
        });

    std::thread([&sender]() { sender.setObjectName("a"); }).join();
    QCoreApplication::processEvents();

    ASSERT_EQ(std::this_thread::get_id(), startedOn);
}

TEST_F(TaskTest, closingAScopeOffTheThreadOfAConnectContextAsserts)
{
    nx::kit::IniConfig::Tweaks iniTweaks;
    iniTweaks.set(&nx::utils::ini().assertCrash, true);

    EXPECT_DEATH_IF_SUPPORTED(
        {
            QObject sender;
            QObject context;
            auto scope = std::make_unique<TaskScope>();
            scope->connect(&sender,
                &QObject::objectNameChanged,
                &context,
                [](QString /*name*/) -> Task<> { co_return; });
            std::thread([&scope]() { scope.reset(); }).join();
        },
        "closed on another thread than a connect\\(\\) context");
}

TEST_F(TaskTest, scopeClosesAfterTheThreadOfItsConnectContextHasFinished)
{
    // No slot runs once the thread of the context has finished, so close() may run elsewhere.
    nx::kit::IniConfig::Tweaks iniTweaks;
    iniTweaks.set(&nx::utils::ini().assertCrash, true);

    EXPECT_EXIT(
        {
            QObject sender;
            auto context = std::make_unique<QObject>();
            auto scope = std::make_unique<TaskScope>();

            QThread thread;
            context->moveToThread(&thread);
            thread.start();
            scope->connect(&sender,
                &QObject::objectNameChanged,
                context.get(),
                [](QString /*name*/) -> Task<> { co_return; });
            thread.quit();
            thread.wait();

            scope.reset();
            std::_Exit(0);
        },
        ::testing::ExitedWithCode(0),
        "");
}

TEST_F(TaskTest, slotQueuedBeforeCloseStartsNoTaskAfterIt)
{
    QObject sender;
    QObject context;
    bool started = false;
    auto scope = std::make_unique<TaskScope>();
    scope->connect(&sender,
        &QObject::objectNameChanged,
        &context,
        [&started](QString /*name*/) -> Task<>
        {
            started = true;
            co_return;
        });

    std::thread([&sender]() { sender.setObjectName("a"); }).join(); //< Queued to this thread.
    scope.reset(); //< No task: the scope's state is freed at once.
    QCoreApplication::processEvents();

    ASSERT_FALSE(started);
}

TEST_F(TaskTest, slotQueuedFromAnotherThreadDoesNotRunOnceItsOwnerIsGone)
{
    struct Owner: QObject
    {
        int value = 0;
        TaskScope scope;
    };

    QObject sender;
    auto owner = std::make_unique<Owner>();
    owner->scope.connect(&sender,
        &QObject::objectNameChanged,
        owner.get(),
        [owner = owner.get()](QString /*name*/) -> Task<>
        {
            owner->value = 42; //< A heap-use-after-free under ASan if it ran.
            co_return;
        });

    std::thread([&sender]() { sender.setObjectName("a"); }).join(); //< Queued to this thread.
    owner.reset();
    QCoreApplication::processEvents();
}

TEST_F(TaskTest, closeTwiceThenTheLastTaskEndsOnAnotherThread)
{
    for (int round = 0; round < 500; ++round)
    {
        std::function<void()> complete;
        std::atomic<int> released = 0;
        auto scope = std::make_unique<TaskScope>();
        scope->spawn(
            [](std::function<void()>* complete) -> Task<>
            {
                co_await makeCallbackSender<>(
                    [complete](const auto& completer)
                    {
                        *complete = [completer]()
                        {
                            completer();
                        };
                    },
                    [](const auto&) noexcept {}); //< Ignores the stop: the API completes it.
            }(&complete));

        scope->close(std::shared_ptr<void>(nullptr, [&released](void*) { ++released; }));
        scope->close(std::shared_ptr<void>(nullptr, [&released](void*) { ++released; }));

        std::thread completing([&complete]() { complete(); });
        scope.reset();
        completing.join();

        ASSERT_EQ(2, released.load()) << "Round " << round;
    }
}

TEST_F(TaskTest, closeKeepingAliveThePartHoldingTheScope)
{
    struct Private
    {
        std::atomic<int> uses = 0;
        TaskScope scope;
    };

    struct Owner
    {
        std::unique_ptr<Private> d = std::make_unique<Private>();

        ~Owner()
        {
            auto& scope = d->scope;
            scope.close(std::move(d));
        }
    };

    // No task pending: close() destroys the part holding the scope inside.
    Owner();

    // The last task ends on another thread racing the owner's destruction, using the part.
    for (int round = 0; round < 500; ++round)
    {
        std::function<void()> complete;
        auto owner = std::make_unique<Owner>();
        owner->d->scope.spawn(
            [](Private* d, std::function<void()>* complete) -> Task<>
            {
                const auto guard = nx::utils::makeScopeGuard([d]() { ++d->uses; });
                co_await makeCallbackSender<>(
                    [complete](const auto& completer)
                    {
                        *complete = [completer]()
                        {
                            completer();
                        };
                    },
                    [](const auto&) noexcept {}); //< Ignores the stop: the API completes it.
                ++d->uses;
            }(owner->d.get(), &complete));

        std::thread completing([&complete]() { complete(); });
        owner.reset();
        completing.join();
        complete = nullptr;
    }
}

TEST_F(TaskTest, onDoneOfATaskEndingOnAnotherThreadMayRunAfterTheScopeIsGone)
{
    std::atomic<bool> running = false;
    std::atomic<bool> release = false;
    std::atomic<bool> scopeDestroyed = false;
    std::atomic<bool> calledAfterDestruction = false;
    std::thread worker;

    auto scope = std::make_unique<TaskScope>();
    scope->spawn(
        [](std::thread* worker, std::atomic<bool>* running, std::atomic<bool>* release)
            -> Task<int>
        {
            co_await makeCallbackSender<>([worker](const auto& completer)
                { *worker = std::thread([completer]() { completer(); }); });
            *running = true;
            waitFor(*release, 5s);
            co_return 42;
        }(&worker, &running, &release),
        [&](int /*value*/) noexcept { calledAfterDestruction = scopeDestroyed.load(); });
    ASSERT_TRUE(waitFor(running, 5s));

    scope.reset();
    scopeDestroyed = true;
    release = true;
    worker.join();

    ASSERT_TRUE(calledAfterDestruction);
}

TEST_F(TaskTest, taskWhoseCompletionIsQueuedToTheClosingThreadUnwindsWhenItRuns)
{
    bool unwound = false;
    std::function<void()> complete;
    auto scope = std::make_unique<TaskScope>();
    scope->spawn(
        [](bool* unwound, std::function<void()>* complete) -> Task<>
        {
            const auto guard = nx::utils::makeScopeGuard([unwound]() { *unwound = true; });
            co_await makeCallbackSender<int>(nx::utils::AsyncHandlerExecutor(qApp),
                [complete](const auto& completer)
                {
                    *complete = [completer]()
                    {
                        completer(1);
                    };
                });
        }(&unwound, &complete));

    std::thread([&complete]() { complete(); }).join(); //< Queues the completion to this thread.

    scope.reset();
    const bool unwoundInsideTheDestructor = unwound;
    QCoreApplication::processEvents();

    ASSERT_FALSE(unwoundInsideTheDestructor);
    ASSERT_TRUE(unwound);
}

TEST_F(TaskTest, joinCancelsTheTasksAndClosesTheScope)
{
    TaskScope scope;
    std::function<void()> heldByTheApi;
    scope.spawn(
        [](std::function<void()>* heldByTheApi) -> Task<>
        {
            // Completes only when stopped: the API never calls back.
            co_await makeCallbackSender<>(
                [heldByTheApi](const auto& completer)
                {
                    *heldByTheApi = [completer]()
                    {
                        completer();
                    };
                });
        }(&heldByTheApi));

    auto joined = std::async(std::launch::async, [&scope]() { stdexec::sync_wait(scope.join()); });
    const auto status = joined.wait_for(5s);
    if (status != std::future_status::ready)
        heldByTheApi = nullptr; //< Ends the task, so that the test fails instead of hanging.
    ASSERT_EQ(std::future_status::ready, status);

    bool spawnedAfterwards = false;
    scope.spawn(
        [](bool* spawnedAfterwards) -> Task<>
        {
            *spawnedAfterwards = true;
            co_return;
        }(&spawnedAfterwards));

    ASSERT_FALSE(spawnedAfterwards);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, noCodeAfterCoAwaitRunsOffTheExecutorThreadOnceItsObjectIsGone)
{
    // The API completes on its own thread after the executor's object is gone: the executor
    // discards the delivery there, and the task ends stopped instead of continuing there.
    auto* target = new QObject();
    std::function<void()> heldByTheApi;
    std::atomic<bool> continued = false;

    TaskScope scope;
    scope.spawn(
        [](QObject* target, std::function<void()>* heldByTheApi, std::atomic<bool>* continued)
            -> Task<>
        {
            co_await makeCallbackSender<>(nx::utils::AsyncHandlerExecutor(target),
                [heldByTheApi](auto completer)
                {
                    *heldByTheApi = [completer]()
                    {
                        completer();
                    };
                });
            *continued = true;
        }(target, &heldByTheApi, &continued));
    ASSERT_TRUE(heldByTheApi);

    delete target;
    std::thread([&heldByTheApi]() { heldByTheApi(); }).join();

    ASSERT_FALSE(continued);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, qtTimerStartedOnAThreadWithoutAnEventLoopFiresOnTheApplicationThread)
{
    // As an AIO thread: a QThread whose run() never calls exec().
    TaskScope scope;
    std::atomic<bool> fired = false;
    std::thread::id firedOn;
    auto* thread = QThread::create(
        [&]()
        {
            scope.spawn(
                [](std::atomic<bool>* fired, std::thread::id* firedOn) -> Task<>
                {
                    co_await qtTimer(1ms);
                    *firedOn = std::this_thread::get_id();
                    *fired = true;
                }(&fired, &firedOn));
        });
    thread->start();
    thread->wait();
    delete thread;

    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!fired && std::chrono::steady_clock::now() < deadline)
    {
        QCoreApplication::processEvents();
        std::this_thread::sleep_for(1ms);
    }

    ASSERT_TRUE(fired);
    ASSERT_EQ(std::this_thread::get_id(), firedOn);
}

TEST_F(TaskTest, unfinishedTaskScopeCountCountsAClosedScopeUntilItsTasksFinish)
{
    const size_t before = unfinishedTaskScopeCount();
    std::function<void()> heldByTheApi;
    {
        TaskScope scope;
        scope.spawn(
            [](std::function<void()>* heldByTheApi) -> Task<>
            {
                co_await makeCallbackSender<>(
                    [heldByTheApi](const auto& completer)
                    {
                        *heldByTheApi = [completer]()
                        {
                            completer();
                        };
                    },
                    [](const auto&) noexcept {}); //< Ignores the stop: the API completes it.
            }(&heldByTheApi));
        scope.close();
        scope.close();
        ASSERT_EQ(before + 1, unfinishedTaskScopeCount()); //< Counted once.
    }
    ASSERT_EQ(before + 1, unfinishedTaskScopeCount());

    heldByTheApi();

    ASSERT_EQ(before, unfinishedTaskScopeCount());
}

// Checks the count OnTestEnd() fails a test on: an expected gtest failure would still trap under
// --gtest_break_on_failure.
TEST_F(TaskTest, runTestListenerCountsAClosedScopeLeftUnfinished)
{
    const auto& info = *::testing::UnitTest::GetInstance()->current_test_info();
    std::function<void()> heldByTheApi;

    // A completion queued to this thread: the listener runs it while it waits.
    {
        nx::utils::test::UnfinishedTaskScopeListener listener(5s);
        listener.OnTestStart(info);
        std::function<void()> complete;
        {
            TaskScope scope;
            scope.spawn(
                [](std::function<void()>* complete) -> Task<>
                {
                    co_await makeCallbackSender<int>(nx::utils::AsyncHandlerExecutor(qApp),
                        [complete](const auto& completer)
                        {
                            *complete = [completer]()
                            {
                                completer(1);
                            };
                        });
                }(&complete));
            std::thread([&complete]() { complete(); }).join(); //< Queued to this thread.
        }
        EXPECT_EQ(0U, listener.waitForClosedScopes());
    }

    // A task that never finishes.
    nx::utils::test::UnfinishedTaskScopeListener listener(50ms);
    listener.OnTestStart(info);
    {
        TaskScope scope;
        scope.spawn(
            [](std::function<void()>* heldByTheApi) -> Task<>
            {
                co_await makeCallbackSender<>(
                    [heldByTheApi](const auto& completer)
                    {
                        *heldByTheApi = [completer]()
                        {
                            completer();
                        };
                    },
                    [](const auto&) noexcept {}); //< Ignores the stop: the API completes it.
            }(&heldByTheApi));
    }
    EXPECT_EQ(1U, listener.waitForClosedScopes());

    heldByTheApi(); //< Finishes it, so that this test leaves nothing behind.
}

namespace {

/**
 * A stop source whose callback registration pauses right after the callback became visible to
 * the stopping thread: where inplace_stop_callback's constructor may be descheduled after adding
 * the callback and before `optional::emplace()` marks the optional engaged.
 */
struct PausingStopSource
{
    std::mutex mutex;
    std::function<void()> registered;
    std::atomic<bool> stopRequested = false;
    std::atomic<bool> callbackVisible = false;
    std::atomic<bool> resumeRegistration = false;
    std::atomic<bool> startReturned = false;
    std::atomic<bool> alive = true; //< False once the stopped task has destroyed the source.
    std::atomic<int> usedAfterDeath = 0;
    std::atomic<int> stoppedDeliveries = 0;
    std::thread::id startThread;
    std::function<void()> destroyOperation; //< As the unwinding coroutine frame does.
};

struct PausingStopToken
{
    PausingStopSource* source = nullptr;

    template<typename Fn>
    struct Callback
    {
        PausingStopSource* source;
        Fn fn;

        template<typename F>
        Callback(PausingStopToken token, F&& f): source(token.source), fn(std::forward<F>(f))
        {
            {
                const std::lock_guard lock(source->mutex);
                source->registered = [this]()
                {
                    this->fn();
                };
            }
            source->callbackVisible = true;
            waitFor(source->resumeRegistration, std::chrono::seconds(5)); //< Descheduled here.
        }

        Callback(Callback&&) = delete;

        ~Callback()
        {
            if (!source->alive)
            {
                ++source->usedAfterDeath; //< inplace_stop_callback would lock the freed source.
                return;
            }
            const std::lock_guard lock(source->mutex);
            source->registered = nullptr;
        }
    };

    template<typename Fn>
    using callback_type = Callback<Fn>;

    bool stop_requested() const noexcept { return source->stopRequested; }
    bool stop_possible() const noexcept { return true; }
    bool operator==(const PausingStopToken&) const noexcept = default;
};

struct PausingStopReceiver
{
    using receiver_concept = stdexec::receiver_t;

    PausingStopSource* source;

    void set_value() && noexcept {}
    void set_error(std::exception_ptr) && noexcept {}

    void set_stopped() && noexcept
    {
        ++source->stoppedDeliveries;

        // As stdexec's awaiter: a completion on another thread waits for start() to return.
        if (std::this_thread::get_id() != source->startThread)
        {
            source->resumeRegistration = true;
            waitFor(source->startReturned, std::chrono::seconds(5));
        }

        // The task unwinds: the frame holding the operation is destroyed, then the stop source
        // its parent owns, such as a when_all's.
        PausingStopSource* const s = source;
        s->destroyOperation();
        s->alive = false;
    }

    auto get_env() const noexcept
    {
        return stdexec::prop{stdexec::get_stop_token, PausingStopToken{source}};
    }
};

} // namespace

TEST_F(TaskTest, stopFiredWhileStartRegistersItsCallbackIsHandledByStart)
{
    PausingStopSource source;
    source.startThread = std::this_thread::get_id();

    auto* operation = new auto(
        stdexec::connect(makeCallbackSender<>([](const auto&) {}), PausingStopReceiver{&source}));
    source.destroyOperation = [operation]()
    {
        delete operation;
    };

    std::thread stopper(
        [&source]()
        {
            waitFor(source.callbackVisible, std::chrono::seconds(5));
            source.stopRequested = true;
            std::function<void()> callback;
            {
                const std::lock_guard lock(source.mutex);
                callback = source.registered;
            }
            if (callback)
                callback(); //< As request_stop() runs it on the stopping thread.
            source.resumeRegistration = true;
        });

    stdexec::start(*operation);
    source.startReturned = true;
    stopper.join();

    ASSERT_EQ(1, source.stoppedDeliveries.load());
    ASSERT_EQ(0, source.usedAfterDeath.load());
}

TEST_F(TaskTest, taskSpawnedAfterRequestStopEndsAtItsFirstSuspension)
{
    TaskScope scope;
    scope.requestStop();

    bool started = false;
    bool continued = false;
    scope.spawn(
        [](bool* started, bool* continued) -> Task<>
        {
            *started = true;
            co_await makeCallbackSender<>([](const auto& completer) { completer(); });
            *continued = true;
        }(&started, &continued));

    ASSERT_TRUE(started);
    ASSERT_FALSE(continued);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, closeSurvivesAStoppedTaskReleasingTheOwner)
{
    // close() stops the task inline; its onDone, destroyed uncalled, releases the last reference
    // to the owner, so the scope is destroyed inside close().
    EXPECT_EXIT(
        {
            struct Owner
            {
                TaskScope scope;
            };
            auto owner = std::make_shared<Owner>();
            std::function<void()> heldByTheApi;
            auto& scope = owner->scope;
            scope.spawn(
                [](std::function<void()>* heldByTheApi) -> Task<int>
                {
                    co_await makeCallbackSender<>(
                        [heldByTheApi](auto completer)
                        {
                            *heldByTheApi = [completer]()
                            {
                                completer();
                            };
                        });
                    co_return 42;
                }(&heldByTheApi),
                [owner = std::move(owner)](int) noexcept {});
            scope.close();
            std::_Exit(0);
        },
        ::testing::ExitedWithCode(0),
        "");
}

TEST_F(TaskTest, joinSurvivesAStoppedTaskReleasingTheOwner)
{
    // The same through a coroutine lambda keeping its owner alive, and join().
    EXPECT_EXIT(
        {
            struct Owner
            {
                TaskScope scope;
            };
            auto owner = std::make_shared<Owner>();
            std::function<void()> heldByTheApi;
            auto& scope = owner->scope;
            scope.spawn(
                [owner = std::move(owner), heldByTheApi = &heldByTheApi]() -> Task<>
                {
                    co_await makeCallbackSender<>(
                        [heldByTheApi](auto completer)
                        {
                            *heldByTheApi = [completer]()
                            {
                                completer();
                            };
                        });
                });
            auto join = scope.join();
            std::_Exit(0);
        },
        ::testing::ExitedWithCode(0),
        "");
}

TEST_F(TaskTest, closeKeepsItsArgumentAliveWhileOnDoneRuns)
{
    std::atomic<bool> running = false;
    std::atomic<bool> release = false;
    std::atomic<bool> released = false;
    std::atomic<bool> inOnDone = false;
    std::atomic<bool> releasedDuringOnDone = false;
    std::thread worker;

    auto scope = std::make_unique<TaskScope>();
    scope->spawn(
        [](std::thread* worker, std::atomic<bool>* running, std::atomic<bool>* release)
            -> Task<int>
        {
            co_await makeCallbackSender<>([worker](const auto& completer)
                { *worker = std::thread([completer]() { completer(); }); });

            // A step on the worker that close() does not stop.
            *running = true;
            waitFor(*release, 5s);
            co_return 1;
        }(&worker, &running, &release),
        [&](int /*value*/) noexcept
        {
            inOnDone = true;
            std::this_thread::sleep_for(100ms); //< As if descheduled here.
            releasedDuringOnDone = released.load();
        });
    ASSERT_TRUE(waitFor(running, 5s));

    scope->close(std::shared_ptr<void>(nullptr, [&released](void*) { released = true; }));
    scope.reset();
    release = true;
    worker.join();

    ASSERT_TRUE(inOnDone);
    ASSERT_FALSE(releasedDuringOnDone);
    ASSERT_TRUE(released);
}

TEST_F(TaskTest, spawnOnDoneMayDestroyTheScopeOwner)
{
    const auto test = [&]() -> Task<int>
    {
        co_await wrapAsyncCall("a");
        co_return 42;
    };

    struct Owner
    {
        TaskScope scope;
    };
    auto owner = std::make_unique<Owner>();
    int result = 0;

    owner->scope.spawn(test(),
        [&owner, &result](int value) noexcept
        {
            result = value;
            owner.reset(); //< Closes the scope, which this task is about to leave.
        });
    EXPECT_EQ(1u, owner->scope.pendingTaskCount());

    triggerAsyncCall();
    EXPECT_EQ(42, result);
    EXPECT_FALSE(owner);
}

TEST_F(TaskTest, spawnOnDoneIsDestroyedWithoutBeingCalledWhenCancelled)
{
    const auto test = [&]() -> Task<int>
    {
        co_await wrapAsyncCall("a");
        co_return 42;
    };

    bool called = false;
    auto capture = std::make_shared<int>(0);
    const std::weak_ptr<int> captureObserver = capture;

    {
        TaskScope scope;
        scope.spawn(test(),
            [&called, capture = std::move(capture)](int /*value*/) noexcept { called = true; });
    } //< Cancels the task.

    EXPECT_FALSE(called);
    EXPECT_TRUE(captureObserver.expired());
}

// Fails each allocation in spawn() in turn, until spawn() succeeds. Every failed spawn() must
// leave nothing behind: no diagnostics entry, no association holding up the scope's destructor,
// and the handler destroyed without being called.
//
// The task completes as soon as it starts, without allocating: start() is noexcept, so a failed
// allocation in the task's own body would terminate instead of testing spawn().
template<typename Spawn>
void assertSpawnLeavesNothingBehindWhenAllocationFails(Spawn spawn)
{
    static constexpr int kMaxAllocations = 100;
    for (int count = 0; count < kMaxAllocations; ++count)
    {
        auto task = []() -> Task<int>
        {
            co_return 42;
        }();

        auto capture = std::make_shared<int>(0);
        const std::weak_ptr<int> captureObserver = capture;
        bool handlerCalled = false;
        bool failed = false;

        TaskScope scope;

        failAllocation(count);
        try
        {
            spawn(scope, std::move(task), std::move(capture), &handlerCalled);
        }
        catch (const std::bad_alloc&)
        {
            failed = true;
        }
        stopFailingAllocations();

        if (!failed)
        {
            EXPECT_TRUE(handlerCalled);
            EXPECT_EQ(0u, scope.pendingTaskCount());
            return; //< Every allocation on the way has been failed once.
        }

        ASSERT_EQ(0u, scope.pendingTaskCount()) << "Allocation " << count;
        ASSERT_TRUE(captureObserver.expired()) << "Allocation " << count;
        ASSERT_FALSE(handlerCalled) << "Allocation " << count;
    } //< ~TaskScope: hangs if a failed spawn() left an association behind.

    FAIL() << "spawn() still fails after " << kMaxAllocations << " allocations";
}

TEST_F(TaskTest, spawnWithHandlerLeavesNothingBehindWhenAllocationFails)
{
    assertSpawnLeavesNothingBehindWhenAllocationFails(
        [](TaskScope& scope, Task<int> task, std::shared_ptr<int> capture, bool* handlerCalled)
        {
            scope.spawn(std::move(task),
                [capture = std::move(capture), handlerCalled](int /*value*/) noexcept
                { *handlerCalled = true; });
        });
}

TEST_F(TaskTest, spawnLeavesNothingBehindWhenAllocationFails)
{
    assertSpawnLeavesNothingBehindWhenAllocationFails(
        [](TaskScope& scope, Task<int> task, std::shared_ptr<int> capture, bool* handlerCalled)
        {
            // The unnamed parameter is still moved into the coroutine frame, which owns it.
            scope.spawn(
                [](Task<int> task, std::shared_ptr<int> /*capture*/, bool* handlerCalled) -> Task<>
                {
                    co_await std::move(task);
                    *handlerCalled = true;
                }(std::move(task), std::move(capture), handlerCalled));
        });
}

TEST_F(TaskTest, throwingInitiateCompletesWithError)
{
    const auto test = []() -> Task<int>
    {
        try
        {
            co_return co_await makeCallbackSender<int>(
                [](const auto& /*completer*/) { throw std::runtime_error("initiate failed"); });
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_STREQ("initiate failed", error.what());
            co_return -1;
        }
    };

    const auto [result] = ex::sync_wait(test()).value();
    EXPECT_EQ(-1, result);
}

TEST_F(TaskTest, throwingInitiateAfterCompletingDropsTheException)
{
    const auto test = []() -> Task<int>
    {
        co_return co_await makeCallbackSender<int>(
            [](const auto& completer)
            {
                completer(42);
                throw std::runtime_error("too late");
            });
    };

    const auto [result] = ex::sync_wait(test()).value();
    EXPECT_EQ(42, result);
}

TEST_F(TaskTest, callbackSenderStartDoesNotAllocate)
{
    struct Receiver
    {
        using receiver_concept = ex::receiver_t;

        bool* completed;

        void set_value() && noexcept { *completed = true; }
        void set_error(std::exception_ptr) && noexcept { ADD_FAILURE() << "set_error"; }
        void set_stopped() && noexcept { ADD_FAILURE() << "set_stopped"; }
    };

    bool completed = false;
    auto operation = ex::connect(
        makeCallbackSender<>([](const auto& completer) { completer(); }), Receiver{&completed});

    failAllocation(0); //< Any allocation in start() would throw inside a noexcept function.
    ex::start(operation);
    stopFailingAllocations();

    EXPECT_TRUE(completed);
}

TEST_F(TaskTest, droppedCompleterCompletesStopped)
{
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        // The initiation drops the completer without stashing it anywhere: nobody could
        // ever complete the operation, so set_stopped is delivered and the task unwinds.
        co_await makeCallbackSender<>([](const auto& /*completer*/) {});

        m_messages.push_back("unreachable");
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kUnwound{
        "scope begin test",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
}

TEST_F(TaskTest, droppedAsyncCallbackUnwindsTask)
{
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        m_messages.push_back(co_await wrapAsyncCall("a"));
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kSuspended{
        "scope begin test",
        "suspend a",
    };
    ASSERT_EQ(kSuspended, m_messages);

    // Destroying the queued callback releases the last completer copy: the task unwinds
    // instead of staying suspended forever.
    dropAsyncCall();

    static const Messages kUnwound{
        "scope begin test",
        "suspend a",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
}

TEST_F(TaskTest, resumeInSuspension)
{
    // The operation completes from within its own initiation. The completion is detected and
    // the coroutine resumes via symmetric transfer only after initiate() returns - bounded stack
    // growth, and the initiation code never runs concurrently with the coroutine body.
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        co_await makeCallbackSender<>(
            [this](const auto& completer)
            {
                m_messages.emplace_back("initiate");
                completer();
                m_messages.emplace_back("initiate finished");
            });
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kFull{
        "scope begin test",
        "initiate",
        "initiate finished", //< initiate() runs to completion first...
        "scope end test", //< ...and only then the coroutine resumes and finishes.
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, inlineCompletionLoopDoesNotGrowStack)
{
    // Each iteration awaits a sender that completes inline within its own initiation. Without
    // symmetric transfer every resumption would nest a stack frame and this loop would
    // overflow the stack long before finishing.
    static constexpr int kIterations = 200'000;

    const auto test = [&]() -> Task<int>
    {
        int count = 0;
        for (int i = 0; i < kIterations; ++i)
            count += co_await makeCallbackSender<int>([](const auto& c) { c(1); });
        co_return count;
    };

    const auto [count] = ex::sync_wait(test()).value();
    ASSERT_EQ(kIterations, count);
}

// KNOWN LIMITATION: with MSVC before 14.50, stdexec resumes the parent from final_suspend with a
// nested call instead of symmetric transfer (STDEXEC_MSVC_CORO_DESTROY_BUG_WORKAROUND, a
// workaround for an MSVC miscompilation), so every level of a completing chain stays on the stack.
#if defined(STDEXEC_MSVC_CORO_DESTROY_BUG_WORKAROUND)
static constexpr bool kSymmetricCompletion = false;
#else
static constexpr bool kSymmetricCompletion = true;
#endif

TEST_F(TaskTest, deepTaskChainDoesNotGrowStack)
{
    // A 100k-deep task chain: both the descent (parent awaiting child) and the completion
    // cascade (child resuming parent through final_suspend) must use symmetric transfer, or
    // the stack overflows. Without symmetric completion only a shallow chain fits.
    static constexpr int kDepth = kSymmetricCompletion ? 100'000 : 1'000;

    struct Recursive
    {
        static Task<int> count(int n)
        {
            if (n == 0)
                co_return 0;
            co_return 1 + co_await count(n - 1);
        }
    };

    const auto [depth] = ex::sync_wait(Recursive::count(kDepth)).value();
    ASSERT_EQ(kDepth, depth);
}

TEST_F(TaskTest, deepCancellationUnwind)
{
    // KNOWN LIMITATION: unlike the value path (see deepTaskChainDoesNotGrowStack, 100'000
    // deep), the cancellation path is NOT symmetric in this stdexec version - unhandled_stopped
    // recursively walks the continuation chain to compute the final resumption target,
    // consuming O(depth) stack. Keep cancellable task chains shallow (iterate, don't recurse).
    static constexpr int kDepth = 1'000;

    struct Recursive
    {
        static Task<> descend(TaskTest* self, int n)
        {
            if (n == 0)
            {
                co_await self->wrapAsyncCall("bottom");
                co_return;
            }

            co_await descend(self, n - 1);
            self->m_messages.push_back("unreachable");
        }
    };

    {
        TaskScope scope;
        scope.spawn(Recursive::descend(this, kDepth));

        static const Messages kSuspended{
            "suspend bottom",
        };
        ASSERT_EQ(kSuspended, m_messages);
    } //< set_stopped propagates up through kDepth frames.

    static const Messages kUnwound{
        "suspend bottom",
    };
    ASSERT_EQ(kUnwound, m_messages); //< No frame resumed its body.
}

TEST_F(TaskTest, resumeOnExecutor)
{
    static const auto threadName = []()
    {
        return QThread::currentThread()->objectName().toStdString();
    };

    QThread thread1;
    thread1.setObjectName("thread1");
    thread1.start();

    QThread thread2;
    thread2.setObjectName("thread2");
    thread2.start();

    QPointer<QObject> object = new QObject();
    object->moveToThread(&thread1);

    struct Context
    {
        TaskTest* test = nullptr;
        QThread* thread2 = nullptr;
        QPointer<QObject> object;
        std::function<void()> quitThreads;
    };

    auto context = std::make_shared<Context>();
    context->test = this;
    context->thread2 = &thread2;
    context->object = object;
    context->quitThreads = [&]()
    {
        thread1.quit();
        thread2.quit();
    };

    // A non-capturing lambda taking the context by value: the coroutine frame must not
    // reference captures that die before the frame does.
    const auto task = [](std::shared_ptr<Context> c) -> Task<>
    {
        auto& messages = c->test->m_messages;

        nx::utils::ScopeGuard guard = [&messages, quit = c->quitThreads]()
        {
            messages.push_back("destroy on " + threadName());
            quit();
        };

        messages.push_back("inside " + threadName());

        co_await resumeOn(nx::utils::AsyncHandlerExecutor());
        messages.push_back("still in " + threadName());

        co_await resumeOn(nx::utils::AsyncHandlerExecutor(c->thread2));
        messages.push_back("switched to " + threadName());

        co_await resumeOn(nx::utils::AsyncHandlerExecutor(c->thread2));
        messages.push_back("remain on " + threadName());

        auto executor = nx::utils::AsyncHandlerExecutor(c->object);

        co_await resumeOn(executor);
        messages.push_back("switched to " + threadName());

        delete c->object.get();
        co_await resumeOn(executor); //< The dropped hop completes stopped: unwinds.

        messages.push_back("unreachable");
    };

    TaskScope scope;

    // Start the coroutine on thread1.
    QMetaObject::invokeMethod(
        object, [&scope, &task, context]() { scope.spawn(task(context)); }, Qt::QueuedConnection);

    ASSERT_TRUE(thread1.wait(QDeadlineTimer(std::chrono::seconds(10))));
    ASSERT_TRUE(thread2.wait(QDeadlineTimer(std::chrono::seconds(10))));

    static const Messages kFull{
        "inside thread1",
        "still in thread1",
        "switched to thread2",
        "remain on thread2",
        "switched to thread1",
        "destroy on thread1",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, stopDuringInitiateRunsOnStopAfterInitiate)
{
    const auto generation = std::make_shared<StopSource>();
    Func stashed;

    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        co_await makeCallbackSender<>(
            [&](const auto& completer)
            {
                m_messages.push_back("initiate begin");

                // Models a stop request from another thread landing while initiate is still
                // queueing its operation.
                generation->request_stop();

                stashed = [completer](std::string)
                {
                    completer();
                };
                m_messages.push_back("operation queued");
            },
            [&](const auto& completer) noexcept
            {
                m_messages.push_back("cancel");
                stashed = nullptr;
                completer.setStopped();
            });

        m_messages.push_back("unreachable");
    };

    TaskScope scope;
    scope.spawn(test(), generation);

    // The stop request is acted on only once initiate has returned: the cancellation always
    // finds the operation it cancels.
    static const Messages kUnwound{
        "scope begin test",
        "initiate begin",
        "operation queued",
        "cancel",
        "scope end test",
    };
    ASSERT_EQ(kUnwound, m_messages);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, completionDuringInitiateIsDeliveredAfterInitiate)
{
    const auto test = [&]() -> Task<>
    {
        Scope s{"test", this};

        const int value = co_await makeCallbackSender<int>(
            [&](const auto& completer)
            {
                completer(42);
                m_messages.push_back("initiate end");
            });

        m_messages.push_back("value " + std::to_string(value));
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kFull{
        "scope begin test",
        "initiate end",
        "value 42",
        "scope end test",
    };
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, concurrentStopDuringStart)
{
    // Races a stop request from another thread against start(). `initiate` keeps the completer,
    // so only onStop can complete an initiated operation: each round must leave nothing pending
    // and call onStop exactly once if `initiate` ran, and never otherwise.
    static constexpr int kRounds = 2000;

    int onStopRounds = 0;
    for (int round = 0; round < kRounds; ++round)
    {
        auto generation = std::make_shared<StopSource>();
        std::function<void()> heldByTheApi;
        std::atomic<bool> initiated = false;
        std::atomic<int> cancelled = 0;

        const auto test = [&]() -> Task<>
        {
            co_await makeCallbackSender<>(
                [&](auto completer)
                {
                    heldByTheApi = [completer]() {};
                    initiated = true;
                },
                [&cancelled](const auto& completer) noexcept
                {
                    ++cancelled;
                    completer.setStopped();
                });
        };

        TaskScope scope;
        std::thread stopper([generation]() { generation->request_stop(); });
        scope.spawn(test(), generation);
        stopper.join();
        closeAndWait(scope);

        ASSERT_EQ(0u, scope.pendingTaskCount()) << "Round " << round;
        ASSERT_EQ(initiated ? 1 : 0, cancelled.load()) << "Round " << round;
        onStopRounds += cancelled;
    }

    ASSERT_GT(onStopRounds, 0); //< The stop usually arrives after `initiate`.
}

namespace {

// An executor running its calls on a dedicated thread, as an AIO thread does.
class WorkerThread
{
public:
    WorkerThread(): m_thread([this]() { run(); }) {}

    ~WorkerThread()
    {
        {
            const std::lock_guard lock(m_mutex);
            m_stopped = true;
        }
        m_condition.notify_one();
        m_thread.join();
    }

    void post(nx::MoveOnlyFunc<void()> func)
    {
        {
            const std::lock_guard lock(m_mutex);
            m_queue.push_back(std::move(func));
        }
        m_condition.notify_one();
    }

    void dispatch(nx::MoveOnlyFunc<void()> func)
    {
        if (isInExecutorThread())
            func();
        else
            post(std::move(func));
    }

    bool isInExecutorThread() const { return std::this_thread::get_id() == id(); }

    std::thread::id id() const { return m_thread.get_id(); }

    /** A CallbackSender takes a pointer executor only for an AIO object. */
    struct Executor
    {
        WorkerThread* worker;

        void dispatch(nx::MoveOnlyFunc<void()> func) const { worker->dispatch(std::move(func)); }
    };

    Executor executor() { return {this}; }

private:
    void run()
    {
        for (;;)
        {
            std::unique_lock lock(m_mutex);
            m_condition.wait(lock, [this]() { return m_stopped || !m_queue.empty(); });
            if (m_queue.empty())
                return;

            auto func = std::move(m_queue.front());
            m_queue.pop_front();
            lock.unlock();
            func();
        }
    }

    std::mutex m_mutex;
    std::condition_variable m_condition;
    std::deque<nx::MoveOnlyFunc<void()>> m_queue;
    bool m_stopped = false;
    std::thread m_thread; //< The last member: it uses the others.
};

// The test thread as a CallbackExecutor: every call runs inline, as on an executor's own thread.
struct ThisThreadExecutor
{
    std::thread::id owner = std::this_thread::get_id();

    void dispatch(nx::MoveOnlyFunc<void()> func) const
    {
        EXPECT_EQ(owner, std::this_thread::get_id());
        func();
    }
};

struct OnDestroy
{
    std::function<void()> func;
    ~OnDestroy() { func(); }
};

} // namespace

TEST_F(TaskTest, onStopRunsOnTheExecutorThread)
{
    WorkerThread worker;
    std::function<void()> pendingCallback;
    std::atomic<bool> initiated = false;
    std::thread::id initiateThread;
    std::thread::id onStopThread;
    std::thread::id unwoundOn;

    const auto test = [&]() -> Task<>
    {
        const OnDestroy probe{[&]() { unwoundOn = std::this_thread::get_id(); }};

        co_await makeCallbackSender<>(
            worker.executor(),
            [&](auto completer)
            {
                initiateThread = std::this_thread::get_id();
                pendingCallback = [completer]()
                {
                    completer();
                };
                initiated = true;
            },
            [&](const auto& completer) noexcept
            {
                onStopThread = std::this_thread::get_id();
                completer.setStopped();
            });
    };

    auto generation = std::make_shared<StopSource>();
    TaskScope scope;
    scope.spawn(test(), generation); //< Queues `initiate` to the worker.
    ASSERT_TRUE(waitFor(initiated, std::chrono::seconds(5)));
    generation->request_stop();
    closeAndWait(scope); //< Waits for the worker to run onStop.

    ASSERT_EQ(worker.id(), initiateThread);
    ASSERT_EQ(worker.id(), onStopThread);
    ASSERT_EQ(worker.id(), unwoundOn);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, stopOnTheExecutorThreadRunsOnStopInline)
{
    WorkerThread worker;
    std::function<void()> pendingCallback;
    std::atomic<bool> unwound = false;
    std::atomic<bool> unwoundInsideRequestStop = false;
    std::atomic<bool> done = false;

    const auto test = [&]() -> Task<>
    {
        const OnDestroy probe{[&]() { unwound = true; }};
        co_await makeCallbackSender<>(worker.executor(),
            [&](auto completer)
            {
                pendingCallback = [completer]()
                {
                    completer();
                };
            });
    };

    auto generation = std::make_shared<StopSource>();
    TaskScope scope;
    scope.spawn(test(), generation);
    worker.post(
        [&]()
        {
            generation->request_stop();
            unwoundInsideRequestStop = unwound.load();
            done = true;
        });

    ASSERT_TRUE(waitFor(done, std::chrono::seconds(5)));
    ASSERT_TRUE(unwoundInsideRequestStop);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, completionQueuedBeforeOnStopSkipsOnStop)
{
    // The handler that completes is running on the executor's thread when another thread
    // requests stop. request_stop() only queues onStop, so it returns without waiting for that
    // thread, and the completion claims the operation first.
    WorkerThread worker;
    std::atomic<bool> handlerEntered = false;
    std::atomic<bool> stopReturned = false;
    std::atomic<bool> handlerTimedOut = false;
    std::atomic<bool> onStopCalled = false;
    std::atomic<int> value = 0;

    const auto test = [&]() -> Task<>
    {
        value = co_await makeCallbackSender<int>(
            worker.executor(),
            [&](auto completer)
            {
                worker.post(
                    [&, completer]()
                    {
                        handlerEntered = true;
                        if (!waitFor(stopReturned, 5s))
                            handlerTimedOut = true;
                        completer(42);
                    });
            },
            [&](const auto& completer) noexcept
            {
                onStopCalled = true;
                completer.setStopped();
            });
    };

    auto generation = std::make_shared<StopSource>();
    TaskScope scope;
    scope.spawn(test(), generation);
    ASSERT_TRUE(waitFor(handlerEntered, 5s)); //< Before it, the stop could be handled first.
    generation->request_stop();
    stopReturned = true;
    closeAndWait(scope);

    ASSERT_FALSE(handlerTimedOut);
    ASSERT_EQ(0, value.load()); //< Discarded: stop was requested before its delivery.
    ASSERT_FALSE(onStopCalled);
}

TEST_F(TaskTest, concurrentCompletionAndStopOnExecutor)
{
    // Races a completion on the executor's thread against a stop request from another thread.
    // Each round must finish with the task completed exactly once, and onStop, if called, must
    // run on the executor's thread.
    static constexpr int kRounds = 2000;
    WorkerThread worker;

    for (int round = 0; round < kRounds; ++round)
    {
        std::atomic<int> finished = 0;
        std::atomic<bool> onStopOnWrongThread = false;

        const auto test = [&]() -> Task<>
        {
            const OnDestroy probe{[&]() { ++finished; }};
            co_await makeCallbackSender<int>(
                worker.executor(),
                [&](auto completer) { worker.post([completer]() { completer(42); }); },
                [&](const auto& completer) noexcept
                {
                    if (std::this_thread::get_id() != worker.id())
                        onStopOnWrongThread = true;
                    completer.setStopped();
                });
        };

        auto generation = std::make_shared<StopSource>();
        TaskScope scope;
        scope.spawn(test(), generation);
        generation->request_stop();
        closeAndWait(scope);

        ASSERT_FALSE(onStopOnWrongThread) << "Round " << round;
        ASSERT_EQ(1, finished.load()) << "Round " << round;
        ASSERT_EQ(0u, scope.pendingTaskCount()) << "Round " << round;
    }
}

TEST_F(TaskTest, stoppedResumeOnUnwindsOnTheStoppingThread)
{
    QThread target;
    target.start();
    QObject blocker;
    blocker.moveToThread(&target);

    // The target thread waits for the stopping thread, so the hop stays queued.
    std::atomic<bool> blocking = false;
    std::atomic<bool> stopped = false;
    std::atomic<bool> stoppedInTime = false;
    QMetaObject::invokeMethod(&blocker,
        [&]()
        {
            blocking = true;
            stoppedInTime = waitFor(stopped, std::chrono::seconds(5));
        });
    ASSERT_TRUE(waitFor(blocking, std::chrono::seconds(5)));

    std::optional<std::thread::id> unwoundOn;
    std::thread::id stoppedOn;
    {
        TaskScope scope;
        auto generation = std::make_shared<StopSource>();
        scope.spawn(
            [](QThread* target, std::optional<std::thread::id>* unwoundOn) -> Task<>
            {
                const OnDestroy probe{[unwoundOn]() { *unwoundOn = std::this_thread::get_id(); }};
                co_await resumeOn(nx::utils::AsyncHandlerExecutor(target));
            }(&target, &unwoundOn),
            generation);
        std::thread(
            [&]()
            {
                stoppedOn = std::this_thread::get_id();
                generation->request_stop();
            })
            .join();
        ASSERT_TRUE(unwoundOn);
        stopped = true;
    }
    target.quit();
    target.wait();

    ASSERT_TRUE(stoppedInTime);
    ASSERT_EQ(stoppedOn, *unwoundOn);
}

TEST_F(TaskTest, closeReturnsWhileTheThreadAQueuedResumeOnTargetsWaitsForIt)
{
    QThread target;
    target.start();
    QObject blocker;
    blocker.moveToThread(&target);

    // As a GUI thread waiting for the thread that destroys a connection, e.g. in pleaseStopSync().
    std::atomic<bool> blocking = false;
    std::atomic<bool> destroyed = false;
    std::atomic<bool> destroyedInTime = false;
    QMetaObject::invokeMethod(&blocker,
        [&]()
        {
            blocking = true;
            destroyedInTime = waitFor(destroyed, std::chrono::seconds(5));
        });
    ASSERT_TRUE(waitFor(blocking, std::chrono::seconds(5)));

    std::atomic<bool> resumed = false;
    {
        TaskScope scope;
        scope.spawn(
            [](QThread* target, std::atomic<bool>* resumed) -> Task<>
            {
                co_await resumeOn(nx::utils::AsyncHandlerExecutor(target));
                *resumed = true;
            }(&target, &resumed));
    }
    destroyed = true;
    target.quit();
    target.wait();

    ASSERT_TRUE(destroyedInTime);
    ASSERT_FALSE(resumed);
}

TEST_F(TaskTest, completionInsideInitiateOnExecutorThreadWaitsForInitiate)
{
    const auto test = [&]() -> Task<>
    {
        const int value = co_await makeCallbackSender<int>(ThisThreadExecutor(),
            [&](const auto& completer)
            {
                completer(42);
                m_messages.push_back("initiate end");
            });

        m_messages.push_back("value " + std::to_string(value));
    };

    TaskScope scope;
    scope.spawn(test());

    static const Messages kFull{"initiate end", "value 42"};
    ASSERT_EQ(kFull, m_messages);
}

TEST_F(TaskTest, completionInsideQueuedInitiateWaitsForInitiate)
{
    // Started on another thread, `initiate` runs from the executor's queue; a completion
    // reported inside it is still delivered after it returns.
    WorkerThread worker;
    std::vector<std::string> messages; //< Written on the worker only.
    std::atomic<bool> done = false;

    const auto test = [&]() -> Task<>
    {
        const int value = co_await makeCallbackSender<int>(worker.executor(),
            [&](const auto& completer)
            {
                completer(42);
                messages.push_back("initiate end");
            });

        messages.push_back("value " + std::to_string(value));
        done = true;
    };

    TaskScope scope;
    scope.spawn(test());
    ASSERT_TRUE(waitFor(done, std::chrono::seconds(5)));
    closeAndWait(scope);

    const std::vector<std::string> kFull{"initiate end", "value 42"};
    ASSERT_EQ(kFull, messages);
}

TEST_F(TaskTest, completionDiscardedByTheExecutorInsideInitiateWaitsForInitiate)
{
    // The executor discards calls once its object is gone. If that happens inside `initiate`,
    // the completion reported there is still delivered after `initiate` returns.
    struct DiscardingExecutor
    {
        const bool* objectGone;

        void dispatch(nx::MoveOnlyFunc<void()> func) const
        {
            if (!*objectGone)
                func();
        }
    };

    // Not a coroutine: one would defer a completion that happens inside start() anyway.
    struct Receiver
    {
        using receiver_concept = ex::receiver_t;

        std::vector<std::string>* messages;

        void set_value() && noexcept { messages->push_back("completed"); }
        void set_error(std::exception_ptr) && noexcept { ADD_FAILURE() << "set_error"; }
        void set_stopped() && noexcept { ADD_FAILURE() << "set_stopped"; }
    };

    bool objectGone = false;
    std::vector<std::string> messages;

    auto operation = ex::connect(
        makeCallbackSender<>(DiscardingExecutor{&objectGone},
            [&](const auto& completer)
            {
                objectGone = true;
                completer();
                messages.push_back("initiate end");
            }),
        Receiver{&messages});
    ex::start(operation);

    const std::vector<std::string> kExpected{"initiate end", "completed"};
    ASSERT_EQ(kExpected, messages);
}

TEST_F(TaskTest, stopInsideInitiateOnExecutorThreadRunsOnStopAfterInitiate)
{
    const auto generation = std::make_shared<StopSource>();
    const auto test = [&]() -> Task<>
    {
        const OnDestroy probe{[&]() { m_messages.push_back("unwound"); }};
        co_await makeCallbackSender<>(
            ThisThreadExecutor(),
            [&](const auto& completer)
            {
                generation->request_stop();
                m_messages.push_back("initiate end");
                m_pending = [completer]()
                {
                    completer();
                };
            },
            [&](const auto& completer) noexcept
            {
                m_messages.push_back("cancel");
                m_pending = nullptr;
                completer.setStopped();
            });
    };

    TaskScope scope;
    scope.spawn(test(), generation);

    static const Messages kUnwound{"initiate end", "cancel", "unwound"};
    ASSERT_EQ(kUnwound, m_messages);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, stopRequestedBeforeInitiateRunsSkipsInitiate)
{
    // The start call is queued to a busy executor thread when stop is requested.
    WorkerThread worker;
    std::atomic<bool> release = false;
    worker.post([&release]() { waitFor(release, std::chrono::seconds(5)); });

    std::atomic<bool> initiated = false;
    std::atomic<bool> onStopCalled = false;
    const auto test = [&]() -> Task<>
    {
        co_await makeCallbackSender<>(
            worker.executor(),
            [&](const auto& /*completer*/) { initiated = true; },
            [&](const auto& completer) noexcept
            {
                onStopCalled = true;
                completer.setStopped();
            });
    };

    auto generation = std::make_shared<StopSource>();
    TaskScope scope;
    scope.spawn(test(), generation);
    generation->request_stop();
    release = true;
    closeAndWait(scope);

    ASSERT_FALSE(initiated);
    ASSERT_FALSE(onStopCalled);
    ASSERT_EQ(0u, scope.pendingTaskCount());
}

TEST_F(TaskTest, stopOnTheExecutorThreadCompletesAQueuedStart)
{
    // As when a GUI event handler destroys the owner of a scope whose task has queued a hop to
    // the GUI thread: the stop completes the task inside close(), before the queued start call
    // runs.
    WorkerThread worker;
    std::atomic<bool> release = false;
    std::atomic<bool> stopped = false;
    std::atomic<bool> initiated = false;
    std::atomic<std::size_t> pendingAfterStop = 1;
    std::thread::id unwoundOn;

    auto generation = std::make_shared<StopSource>();
    TaskScope scope;
    worker.post(
        [&]()
        {
            waitFor(release, std::chrono::seconds(5));
            generation->request_stop();
            pendingAfterStop = scope.pendingTaskCount();
            stopped = true;
        });

    scope.spawn(
        [](WorkerThread* worker, std::atomic<bool>* initiated, std::thread::id* unwoundOn)
            -> Task<>
        {
            const OnDestroy probe{[unwoundOn]() { *unwoundOn = std::this_thread::get_id(); }};
            co_await makeCallbackSender<>(
                worker->executor(), [initiated](const auto& /*completer*/) { *initiated = true; });
        }(&worker, &initiated, &unwoundOn),
        generation);
    release = true;

    ASSERT_TRUE(waitFor(stopped, std::chrono::seconds(5)));
    closeAndWait(scope);

    ASSERT_EQ(0, pendingAfterStop);
    ASSERT_FALSE(initiated);
    ASSERT_EQ(worker.id(), unwoundOn);
}

TEST_F(TaskTest, completionAndStopDiscardedOnTwoThreadsCompleteOnce)
{
    // The executor's object is gone after `initiate`, as with AsyncHandlerExecutor(QObject*):
    // a completion and a stop request on two threads are each discarded on their own thread.
    struct GoneAfterInitiate
    {
        std::shared_ptr<std::atomic<bool>> gone = std::make_shared<std::atomic<bool>>(false);

        void dispatch(nx::MoveOnlyFunc<void()> func) const
        {
            if (!*gone)
                func();
        }
    };

    struct Receiver
    {
        using receiver_concept = ex::receiver_t;

        std::atomic<int>* completions;
        StopToken token;

        void set_value(int) && noexcept { ++*completions; }
        void set_error(std::exception_ptr) && noexcept { ++*completions; }
        void set_stopped() && noexcept { ++*completions; }

        [[nodiscard]] auto get_env() const noexcept { return ex::prop{ex::get_stop_token, token}; }
    };

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (int round = 0; round < 2'000 && std::chrono::steady_clock::now() < deadline; ++round)
    {
        StopSource source;
        std::atomic<int> completions = 0;
        std::function<void()> complete;
        const GoneAfterInitiate executor;

        auto operation = ex::connect(
            makeCallbackSender<int>(executor,
                [&complete](auto completer)
                {
                    complete = [completer]()
                    {
                        completer(1);
                    };
                }),
            Receiver{&completions, source.get_token()});
        ex::start(operation);
        *executor.gone = true;

        std::atomic<int> ready = 0;
        std::atomic<bool> completed = false;
        std::atomic<bool> stopped = false;
        const auto together = [&ready]()
        {
            ++ready;
            while (ready < 2)
                std::this_thread::yield();
        };

        std::thread completing(
            [&]()
            {
                together();
                complete();
                completed = true;
            });
        std::thread stopping(
            [&]()
            {
                together();
                source.request_stop();
                stopped = true;
            });

        // A thread stuck in a double delivery cannot be joined: terminate instead of hanging.
        ASSERT_TRUE(waitFor(completed, std::chrono::seconds(5))) << "Round " << round;
        ASSERT_TRUE(waitFor(stopped, std::chrono::seconds(5))) << "Round " << round;
        completing.join();
        stopping.join();
        ASSERT_EQ(1, completions.load()) << "Round " << round;
    }
}

TEST_F(TaskTest, blockingOnStopWithoutExecutorDoesNotDeadlock)
{
    // Without an executor, onStop runs on the stopping thread and waits there for the thread
    // reporting the completion, as a synchronous cancel does. The completion is queued behind
    // onStop instead of waiting for it.
    std::atomic<bool> handlerEntered = false;
    std::atomic<bool> onStopEntered = false;
    std::atomic<bool> handlerReturned = false;
    std::atomic<bool> onStopTimedOut = false;
    std::atomic<int> finished = 0;
    std::thread completingThread;

    const auto test = [&]() -> Task<>
    {
        const OnDestroy probe{[&]() { ++finished; }};
        co_await makeCallbackSender<int>(
            [&](auto completer)
            {
                completingThread = std::thread(
                    [&, completer]()
                    {
                        handlerEntered = true;
                        waitFor(onStopEntered, 5s);
                        completer(42);
                        handlerReturned = true;
                    });
            },
            [&](const auto& completer) noexcept
            {
                onStopEntered = true;
                if (!waitFor(handlerReturned, 5s)) //< The synchronous cancel.
                    onStopTimedOut = true;
                completer.setStopped();
            });
    };

    auto generation = std::make_shared<StopSource>();
    TaskScope scope;
    scope.spawn(test(), generation);
    ASSERT_TRUE(waitFor(handlerEntered, 5s));
    generation->request_stop();
    completingThread.join();
    closeAndWait(scope);

    ASSERT_FALSE(onStopTimedOut);
    ASSERT_EQ(1, finished.load());
}

TEST_F(TaskTest, cancelledWhenPropertyLeavesNoListeners)
{
    QObject object;
    for (int i = 0; i < 10; ++i)
    {
        TaskScope scope;
        auto generation = std::make_shared<StopSource>();
        scope.spawn(
            [](QObject* object) -> Task<>
            {
                co_await whenProperty(object, "objectName", [](const QVariant&) { return false; });
            }(&object),
            generation);
        generation->request_stop();
    }

    ASSERT_EQ(0, object.children().size());
}
TEST_F(TaskTest, sharedStopSourceOutlivesOwnerReference)
{
    Func pendingOperation;
    Func stashedCancel;
    bool stopSeenOnUnwind = false;

    const auto test = [&](StopToken token) -> Task<>
    {
        nx::utils::ScopeGuard guard = [&stopSeenOnUnwind, token]()
        {
            stopSeenOnUnwind = token.stop_requested(); //< Reads the source during unwind.
        };

        // The stop path completes later, as a cancellation on another thread would.
        co_await makeCallbackSender<>(
            [&](const auto& completer)
            {
                pendingOperation = [completer](std::string)
                {
                    completer();
                };
            },
            [&](const auto& completer) noexcept
            {
                stashedCancel = [completer](std::string)
                {
                    completer.setStopped();
                };
            });
    };

    TaskScope scope;

    auto generation = std::make_shared<StopSource>();
    scope.spawn(test(generation->get_token()), generation);

    // Restart: the owner replaces its source while the old task is still being cancelled.
    generation->request_stop();
    generation = std::make_shared<StopSource>();

    ASSERT_EQ(1u, scope.pendingTaskCount());
    ASSERT_TRUE(stashedCancel);
    std::exchange(stashedCancel, nullptr)({});

    ASSERT_EQ(0u, scope.pendingTaskCount());
    ASSERT_TRUE(stopSeenOnUnwind);
}

TEST_F(TaskTest, whenPropertyConditionNotCalledAfterStop)
{
    QObject object;
    object.setObjectName("initial");

    int conditionCalls = 0;

    const auto test = [&]() -> Task<>
    {
        co_await whenProperty(&object,
            "objectName",
            [&conditionCalls](const QVariant& value)
            {
                ++conditionCalls;
                return value.toString() == "expected";
            });
    };

    TaskScope scope;
    const auto generation = std::make_shared<StopSource>();
    scope.spawn(test(), generation);
    ASSERT_EQ(1, conditionCalls); //< The initial check.

    generation->request_stop();
    ASSERT_EQ(0u, scope.pendingTaskCount());

    object.setObjectName("other");
    object.setObjectName("expected");
    ASSERT_EQ(1, conditionCalls);
}

namespace {

struct ScopeOwner
{
    TaskScope scope;
};

} // namespace

TEST_F(TaskTest, onDoneMayDestroyTheOwnerByReleasingACapture)
{
    EXPECT_EXIT(
        {
            auto owner = std::make_shared<ScopeOwner>();
            std::function<void()> complete;
            auto& scope = owner->scope;
            scope.spawn(
                [](std::function<void()>* complete) -> Task<int>
                {
                    co_await makeCallbackSender<>(
                        [complete](auto completer)
                        {
                            *complete = [completer]()
                            {
                                completer();
                            };
                        });
                    co_return 42;
                }(&complete),
                [owner = std::move(owner)](int /*value*/) noexcept {});
            complete();
            std::_Exit(0);
        },
        ::testing::ExitedWithCode(0),
        "");
}

TEST_F(TaskTest, uncalledOnDoneMayDestroyTheOwnerByReleasingACapture)
{
    EXPECT_EXIT(
        {
            auto owner = std::make_shared<ScopeOwner>();
            std::function<void()> heldByTheApi;
            auto& scope = owner->scope;
            scope.spawn(
                [](std::function<void()>* heldByTheApi) -> Task<int>
                {
                    co_await makeCallbackSender<>(
                        [heldByTheApi](auto completer)
                        {
                            *heldByTheApi = [completer]()
                            {
                                completer();
                            };
                        });
                    co_return 42;
                }(&heldByTheApi),
                [owner = std::move(owner)](int /*value*/) noexcept {});
            heldByTheApi = nullptr; //< The API drops the callback: the task ends stopped.
            std::_Exit(0);
        },
        ::testing::ExitedWithCode(0),
        "");
}

TEST_F(TaskTest, spawnKeepsACoroutineLambdaAliveWhileItRuns)
{
    std::function<void()> complete;
    std::string read;
    TaskScope scope;
    scope.spawn(
        [complete = &complete, read = &read, captured = std::string(64, 'x')]() -> Task<>
        {
            co_await makeCallbackSender<>(
                [complete](auto completer)
                {
                    *complete = [completer]()
                    {
                        completer();
                    };
                });
            *read = captured; //< Read after a suspension, from the lambda object.
        });

    complete();

    ASSERT_EQ(std::string(64, 'x'), read);
}

TEST_F(TaskTest, noCodeAfterCoAwaitRunsOnceTheTaskIsStopped)
{
    // The completion is claimed on the API's thread and queued to the executor's thread, which
    // closes the scope before running it.
    struct ManualExecutor
    {
        struct Shared
        {
            bool onItsThread = true;
            std::vector<nx::MoveOnlyFunc<void()>> queue;
        };

        std::shared_ptr<Shared> shared = std::make_shared<Shared>();

        void dispatch(nx::MoveOnlyFunc<void()> func) const
        {
            if (shared->onItsThread)
                func();
            else
                shared->queue.push_back(std::move(func));
        }
    };

    const ManualExecutor executor;
    std::function<void()> complete;
    bool continued = false;
    {
        TaskScope scope;
        scope.spawn(
            [](ManualExecutor executor, std::function<void()>* complete, bool* continued) -> Task<>
            {
                co_await makeCallbackSender<>(executor,
                    [complete](auto completer)
                    {
                        *complete = [completer]()
                        {
                            completer();
                        };
                    });
                *continued = true;
            }(executor, &complete, &continued));
        ASSERT_TRUE(complete);

        executor.shared->onItsThread = false;
        complete();
        executor.shared->onItsThread = true;
        ASSERT_FALSE(continued);

        scope.close();
    }

    // The executor's thread runs the queued completion: the task unwinds.
    auto queue = std::move(executor.shared->queue);
    for (auto& call: queue)
        call();

    ASSERT_FALSE(continued);
}

TEST_F(TaskTest, executorLessValueContinuesOnTheCompletingThread)
{
    // completer() and a stop on two threads at once: a value never continues on the stopping one.
    int valuesOnStoppingThread = 0;
    for (int round = 0; round < 2000; ++round)
    {
        std::function<void()> complete;
        std::atomic<std::thread::id> continuedOn{};
        TaskScope scope;
        scope.spawn(
            [](std::function<void()>* complete,
                std::atomic<std::thread::id>* continuedOn) -> Task<>
            {
                co_await makeCallbackSender<>(
                    [complete](auto completer)
                    {
                        *complete = [completer]()
                        {
                            completer();
                        };
                    });
                *continuedOn = std::this_thread::get_id();
            }(&complete, &continuedOn));

        std::atomic<int> ready = 0;
        const auto together = [&ready]()
        {
            ++ready;
            while (ready < 2)
                std::this_thread::yield();
        };

        std::thread completing(
            [&]()
            {
                together();
                complete();
            });
        std::thread stopping(
            [&]()
            {
                together();
                scope.requestStop();
            });
        const auto stoppingId = stopping.get_id();
        completing.join();
        stopping.join();

        if (continuedOn.load() == stoppingId)
            ++valuesOnStoppingThread;
    }

    ASSERT_EQ(0, valuesOnStoppingThread);
}

TEST_F(TaskTest, initiateAndOnStopAreDestroyedBeforeTheCoroutineContinues)
{
    struct Flags
    {
        bool initiateDestroyed = false;
        bool onStopDestroyed = false;
        bool destroyedBeforeContinuing = false;
    };

    const auto flags = std::make_shared<Flags>();
    std::function<void()> complete;

    const auto test = [](std::shared_ptr<Flags> flags, std::function<void()>* complete) -> Task<>
    {
        co_await makeCallbackSender<>(
            [complete,
                probe = std::make_shared<OnDestroy>(
                    [flags]() { flags->initiateDestroyed = true; })](auto completer)
            {
                *complete = [completer]()
                {
                    completer();
                };
            },
            [probe = std::make_shared<OnDestroy>([flags]() { flags->onStopDestroyed = true; })](
                const auto& completer) noexcept { completer.setStopped(); });
        flags->destroyedBeforeContinuing = flags->initiateDestroyed && flags->onStopDestroyed;
    };

    TaskScope scope;
    scope.spawn(test(flags, &complete));
    const auto keepTheApiCallback = complete; //< The API holds a Completer after the completion.
    complete();

    ASSERT_TRUE(flags->destroyedBeforeContinuing);
}

namespace {

// Like nx::network::http::ClientPool::Context: the value holds the callback it was passed to,
// and so the Completer.
struct ReplyHoldingItsCallback
{
    explicit ReplyHoldingItsCallback(std::atomic<bool>* destroyed): destroyed(destroyed) {}
    ~ReplyHoldingItsCallback() { *destroyed = true; }

    std::atomic<bool>* const destroyed;
    std::function<void()> completionFunc;
};

} // namespace

TEST_F(TaskTest, valueDiscardedOnStopIsReleased)
{
    std::atomic<bool> replyDestroyed = false;
    bool continued = false;
    const auto source = std::make_shared<StopSource>();
    {
        TaskScope scope;
        scope.spawn(
            [](std::atomic<bool>* replyDestroyed, StopSource* source, bool* continued) -> Task<>
            {
                co_await makeCallbackSender<std::shared_ptr<ReplyHoldingItsCallback>>(
                    [replyDestroyed, source](const auto& completer)
                    {
                        auto reply = std::make_shared<ReplyHoldingItsCallback>(replyDestroyed);
                        reply->completionFunc = [completer]() {};
                        completer(reply); //< Delivered after `initiate` returns.
                        source->request_stop(); //< So the value is discarded.
                    });
                *continued = true;
            }(&replyDestroyed, source.get(), &continued),
            source);
    }

    ASSERT_FALSE(continued);
    ASSERT_TRUE(replyDestroyed);
}

namespace {

std::atomic<int> g_liveStressValues = 0;

struct LiveStressValue
{
    LiveStressValue() { ++g_liveStressValues; }
    LiveStressValue(const LiveStressValue&) { ++g_liveStressValues; }
    LiveStressValue& operator=(const LiveStressValue&) = default;
    ~LiveStressValue() { --g_liveStressValues; }
};

struct StressValue
{
    LiveStressValue live;
    std::function<void()> heldCompleter; //< As a reply object holding its callback.
};

struct StressProbe
{
    std::atomic<int> completions = 0;
    std::atomic<int> inUserCode = 0;
    std::atomic<bool> overlapped = false;
    std::atomic<bool> onStopAfterCompletion = false;
    std::atomic<bool> deliveredDuringUserCode = false;
    std::atomic<bool> completed = false;
};

struct StressReceiver
{
    using receiver_concept = stdexec::receiver_t;

    StressProbe* probe;
    StopSource* source;

    void set_value(StressValue&&) && noexcept { complete(); }
    void set_stopped() && noexcept { complete(); }
    void set_error(std::exception_ptr) && noexcept { complete(); }

    auto get_env() const noexcept
    {
        return stdexec::prop{stdexec::get_stop_token, source->get_token()};
    }

    void complete() const
    {
        ++probe->completions;
        probe->completed = true;
    }
};

/** Runs on a worker, inline, or drops the call: on the dispatching thread or on the worker. */
struct StressExecutor
{
    enum class Mode
    {
        inlineOnAnyThread,
        worker,
        dropping
    };

    WorkerThread* worker;
    Mode mode;

    bool isInExecutorThread() const
    {
        return mode == Mode::inlineOnAnyThread || worker->isInExecutorThread();
    }

    void dispatch(nx::MoveOnlyFunc<void()> func) const
    {
        thread_local std::minstd_rand random(std::random_device{}());
        if (mode == Mode::dropping && random() % 4 == 0)
            return; //< Destroyed uncalled here, also on the executor's own thread.

        if (isInExecutorThread())
            return func();

        const bool dropThere = mode == Mode::dropping && random() % 4 == 0;
        worker->post(
            [func = std::move(func), dropThere]() mutable
            {
                if (!dropThere)
                    func();
            });
    }
};

} // namespace

TEST_F(TaskTest, callbackSenderStress)
{
    // Start, stop, completion, a dropped callback and discarded calls, on several threads in
    // random order. Every round must complete exactly once, never overlap `initiate` and
    // `onStop`, never deliver while either runs or call `onStop` after the completion, never
    // lose a stop, and leak nothing.
    using Mode = StressExecutor::Mode;

    WorkerThread worker;
    std::minstd_rand random(20261120);
    int stuckRounds = 0;
    int badRounds = 0;

    for (int round = 0; round < 20000; ++round)
    {
        StressProbe probe;
        StopSource source;
        const auto mode = static_cast<Mode>(random() % 3);

        // Value, setStopped(), drop the callback, keep it (then only a stop completes), or a value
        // from the worker. An executor that discards calls has an API that drops its callbacks.
        enum ApiAction
        {
            value,
            stopped,
            drop,
            keep,
            valueFromWorker
        };
        static constexpr ApiAction kActions[] = {value, stopped, drop, keep, valueFromWorker};
        static constexpr ApiAction kDroppingActions[] = {value, stopped, drop, valueFromWorker};
        const ApiAction apiAction =
            mode == Mode::dropping ? kDroppingActions[random() % 4] : kActions[random() % 5];
        const bool requestStop = apiAction == keep || random() % 4 != 0;
        const bool onStopCancels = apiAction == keep || random() % 2 == 0;

        std::mutex apiMutex;
        std::function<void(int)> api; //< Set by `initiate`.
        std::function<void(int)> kept; //< The callback the API keeps until the round ends.

        const auto enter = [&probe]()
        {
            if (++probe.inUserCode > 1)
                probe.overlapped = true;
        };
        const auto leave = [&probe]()
        {
            if (probe.completed)
                probe.deliveredDuringUserCode = true;
            --probe.inUserCode;
        };

        auto sender = makeCallbackSender<StressValue>(
            StressExecutor{&worker, mode},
            [&](const auto& completer)
            {
                enter();
                const std::lock_guard lock(apiMutex);
                api = [completer](int action)
                {
                    if (action == value)
                    {
                        StressValue result;
                        result.heldCompleter = [completer]() {};
                        completer(std::move(result));
                    }
                    else if (action == stopped)
                    {
                        completer.setStopped();
                    }
                };
                leave();
            },
            [&, onStopCancels](const auto& completer) noexcept
            {
                enter();
                if (probe.completed)
                    probe.onStopAfterCompletion = true;
                if (onStopCancels)
                    completer.setStopped();
                leave();
            });

        auto* operation =
            new auto(stdexec::connect(std::move(sender), StressReceiver{&probe, &source}));

        std::atomic<int> ready = 0;
        const auto together = [&ready]()
        {
            ++ready;
            while (ready < 3)
                std::this_thread::yield();
        };

        std::thread apiThread(
            [&]()
            {
                together();
                std::function<void(int)> call;
                const auto deadline = std::chrono::steady_clock::now() + 5s;
                while (!probe.completed && std::chrono::steady_clock::now() < deadline)
                {
                    {
                        const std::lock_guard lock(apiMutex);
                        call = std::exchange(api, nullptr);
                    }
                    if (call)
                        break;
                    std::this_thread::yield();
                }
                if (!call)
                    return;
                if (apiAction == keep)
                    kept = std::move(call);
                else if (apiAction == valueFromWorker)
                    worker.post([call = std::move(call)]() { call(value); });
                else
                    call(apiAction); //< Then destroys its Completer copy.
            });
        std::thread stopping(
            [&]()
            {
                together();
                if (requestStop)
                    source.request_stop();
            });

        together();
        stdexec::start(*operation);

        apiThread.join();
        stopping.join();

        if (!waitFor([&probe]() { return probe.completed.load(); }, 5s))
        {
            ++stuckRounds;
            kept = nullptr; //< Completes it; the operation leaks rather than risk a running call.
            continue;
        }
        kept = nullptr;

        // The worker may still run a call holding the State: let it finish first.
        std::atomic<bool> drained = false;
        worker.post([&drained]() { drained = true; });
        ASSERT_TRUE(waitFor(drained, 5s));
        {
            const std::lock_guard lock(apiMutex);
            api = nullptr;
        }
        delete operation;

        if (probe.completions != 1 || probe.overlapped || probe.onStopAfterCompletion
            || probe.deliveredDuringUserCode)
        {
            ++badRounds;
        }
    }

    ASSERT_EQ(0, stuckRounds);
    ASSERT_EQ(0, badRounds);
    ASSERT_EQ(0, g_liveStressValues.load());
}

TEST_F(TaskTest, deliveredValueHoldingItsCompleterIsReleased)
{
    // A value whose move is a copy: the receiver leaves the delivered value intact.
    struct CopyOnlyReply
    {
        CopyOnlyReply() = default;
        CopyOnlyReply(const CopyOnlyReply&) = default; //< Suppresses the move constructor.

        std::function<void()> callback; //< As a reply object holding its callback.
    };

    auto token = std::make_shared<int>(0);
    const std::weak_ptr<int> weak = token;
    {
        const auto result = stdexec::sync_wait(makeCallbackSender<CopyOnlyReply>(
            [token = std::move(token)](auto completer)
            {
                CopyOnlyReply reply;
                reply.callback = [completer, token]() {};
                completer(reply);
            }));
        ASSERT_TRUE(result.has_value());
    }

    ASSERT_TRUE(weak.expired());
}

TEST_F(TaskTest, noCatchBlockRunsOnceTheTaskIsStopped)
{
    TaskScope scope;
    bool caught = false;
    scope.spawn(
        [](TaskScope* scope, bool* caught) -> Task<>
        {
            try
            {
                co_await makeCallbackSender<>(
                    [scope](auto /*completer*/)
                    {
                        scope->requestStop();
                        throw std::runtime_error("failed");
                    });
            }
            catch (const std::exception&)
            {
                *caught = true;
            }
        }(&scope, &caught));

    ASSERT_FALSE(caught);
}

TEST_F(TaskTest, noCatchBlockRunsAfterRunAllOnceTheTaskIsStopped)
{
    TaskScope scope;
    bool caught = false;
    scope.spawn(
        [](TaskScope* scope, bool* caught) -> Task<>
        {
            std::vector<Task<int>> tasks;
            tasks.push_back(
                [](TaskScope* scope) -> Task<int>
                {
                    scope->requestStop();
                    throw std::runtime_error("failed");
                    co_return 0;
                }(scope));
            try
            {
                co_await runAll(std::move(tasks));
            }
            catch (const std::exception&)
            {
                *caught = true;
            }
        }(&scope, &caught));

    ASSERT_FALSE(caught);
}

namespace {

/** Explores every path through a run: replays a prefix of choices, then takes option 0. */
class ChoiceExplorer
{
public:
    int choose(int count)
    {
        if (m_position < m_points.size())
            return m_points[m_position++].taken;

        m_points.push_back({0, count});
        ++m_position;
        return 0;
    }

    /** Moves to the next path; false once every path was taken. */
    bool next()
    {
        while (!m_points.empty() && m_points.back().taken + 1 >= m_points.back().count)
            m_points.pop_back();
        if (m_points.empty())
            return false;

        ++m_points.back().taken;
        m_position = 0;
        return true;
    }

private:
    struct Point
    {
        int taken;
        int count;
    };

    std::vector<Point> m_points;
    size_t m_position = 0;
};

enum class SimThread
{
    main,
    executor,
    api,
    stopper
};

int g_liveSimValues = 0;

struct LiveSimValue
{
    LiveSimValue() { ++g_liveSimValues; }
    LiveSimValue(const LiveSimValue&) { ++g_liveSimValues; }
    LiveSimValue& operator=(const LiveSimValue&) = default;
    ~LiveSimValue() { --g_liveSimValues; }
};

struct SimValue
{
    LiveSimValue live;
    std::function<void()> heldCompleter; //< As a reply object holding its callback.
};

/**
 * One thread of the OS plays all threads of the operation: `current` is the thread that runs the
 * code in progress. Other threads take steps in the middle of `initiate` and `onStop`, and, while
 * the executor's thread is idle, while the API's thread is about to use the executor after
 * storing a completion. On delivery the task resumes and destroys the executor's object, so no
 * thread may use the executor afterwards.
 *
 * Not modelled, as code nests here: the executor's thread returning from user code while the API's
 * thread is paused, which completingThreadUsesTheAioObjectOnlyBeforeTheDelivery covers; a pause
 * inside the stop handler, which the delivery waits for; an executor's object moving to another
 * thread.
 */
struct Sim
{
    enum ApiAction
    {
        value,
        stopped,
        drop
    };

    ChoiceExplorer* explorer;
    SimThread current = SimThread::main;
    bool executorAlive = true;
    std::deque<nx::MoveOnlyFunc<void()>> queue;
    std::function<void(ApiAction)> api; //< Holds the Completer while the API has it.

    // Leaked by a path that does not complete: its stop callback stays registered.
    StopSource& source = *new StopSource();
    bool onStopCancels = false;

    int initiateCalls = 0;
    int onStopCalls = 0;
    int deliveries = 0;
    bool inUserCode = false;
    int executorFrames = 0; //< The executor's thread is running code if not 0.
    bool inStart = false; //< The task resumes only once start() returns.
    bool taskResumed = false;
    std::vector<std::string> violations;

    int choose(int count) { return explorer->choose(count); }

    void check(bool condition, const char* what)
    {
        if (!condition)
            violations.push_back(what);
    }

    template<typename Fn>
    void onThread(SimThread thread, Fn fn)
    {
        const auto saved = std::exchange(current, thread);
        if (thread == SimThread::executor)
            ++executorFrames;
        fn();
        if (thread == SimThread::executor)
            --executorFrames;
        current = saved;
    }

    bool executorThreadFree() const
    {
        return current == SimThread::executor || executorFrames == 0;
    }

    /** On the API's thread, or on the executor's when it is free, also from inside user code. */
    void callApi(ApiAction action)
    {
        const auto thread =
            executorThreadFree() && choose(2) == 1 ? SimThread::executor : SimThread::api;
        onThread(thread,
            [this, action]()
            {
                auto call = std::exchange(api, nullptr);
                if (action != drop)
                    call(action);
                call = nullptr; //< The API's Completer copy goes here.
            });
    }

    void requestStop(SimThread thread)
    {
        onThread(thread, [this]() { source.request_stop(); });
    }

    void runQueuedCall()
    {
        onThread(SimThread::executor,
            [this]()
            {
                auto call = std::move(queue.front());
                queue.pop_front();
                call();
            });
    }

    /**
     * The API's thread is about to use the executor after storing a completion: the executor's
     * thread may run its queued calls meanwhile. The stop handler's use needs no such step: the
     * delivery waits for the handler to return.
     */
    void usingExecutor()
    {
        check(!taskResumed, "executor used after the task resumed");
        if (current != SimThread::api)
            return;

        while (executorAlive && executorFrames == 0 && !queue.empty() && choose(2) == 1)
            runQueuedCall();
    }

    /**
     * Lets the other threads act while the executor's thread runs user code, which may also
     * destroy the executor's object.
     */
    void interleave()
    {
        for (;;)
        {
            std::vector<std::function<void()>> steps;
            if (executorAlive)
                steps.push_back([this]() { executorDies(); });
            if (!source.stop_requested())
            {
                steps.push_back([this]() { requestStop(SimThread::stopper); });
                if (current == SimThread::executor)
                    steps.push_back([this]() { requestStop(SimThread::executor); });
            }
            if (api)
            {
                steps.push_back([this]() { callApi(value); });
                steps.push_back([this]() { callApi(stopped); });
                steps.push_back([this]() { callApi(drop); });
            }
            const int step = choose((int) steps.size() + 1);
            if (step == (int) steps.size())
                return;
            steps[step]();
        }
    }

    void enterUserCode()
    {
        check(current == SimThread::executor, "user code off the executor's thread");
        check(!inUserCode, "initiate and onStop overlap");
        check(deliveries == 0, "user code after the delivery");
        inUserCode = true;
    }

    void leaveUserCode() { inUserCode = false; }

    void delivered(bool isValueOrError)
    {
        ++deliveries;
        if (!inStart)
            taskResumed = true;
        check(deliveries == 1, "delivered twice");
        check(!inUserCode, "delivered while initiate or onStop runs");
        check(!executorAlive || current == SimThread::executor,
            "delivered off the executor's thread while it is alive");
        check(!isValueOrError || !source.stop_requested(), "value or error delivered after stop");
    }

    // Its object dies: the queued calls are destroyed on its thread, and the API drops the
    // callbacks it holds.
    void executorDies()
    {
        onThread(SimThread::executor,
            [this]()
            {
                executorAlive = false;
                auto calls = std::move(queue);
                calls.clear();
                api = nullptr;
            });
    }
};

struct SimExecutor
{
    Sim* sim;

    bool isInExecutorThread() const
    {
        sim->usingExecutor();
        return sim->current == SimThread::executor;
    }

    void dispatch(nx::MoveOnlyFunc<void()> func) const
    {
        sim->usingExecutor();
        if (!sim->executorAlive)
            return; //< Destroyed uncalled here: its object is gone.
        if (isInExecutorThread())
            return func();
        sim->queue.push_back(std::move(func));
    }
};

struct SimReceiver
{
    using receiver_concept = stdexec::receiver_t;

    Sim* sim;

    void set_value(SimValue&&) && noexcept { sim->delivered(/*isValueOrError*/ true); }
    void set_stopped() && noexcept { sim->delivered(/*isValueOrError*/ false); }
    void set_error(std::exception_ptr) && noexcept { sim->delivered(/*isValueOrError*/ true); }

    auto get_env() const noexcept
    {
        return stdexec::prop{stdexec::get_stop_token, sim->source.get_token()};
    }
};

std::vector<std::string> runSimPath(ChoiceExplorer* explorer)
{
    Sim sim{explorer};
    sim.onStopCancels = sim.choose(2) == 1;
    const bool startOnExecutor = sim.choose(2) == 1;

    auto sender = makeCallbackSender<SimValue>(
        SimExecutor{&sim},
        [&sim](const auto& completer)
        {
            sim.enterUserCode();
            ++sim.initiateCalls;
            sim.check(sim.initiateCalls == 1, "initiate called twice");
            sim.api = [completer](Sim::ApiAction action)
            {
                if (action == Sim::value)
                {
                    SimValue result;
                    result.heldCompleter = [completer]() {};
                    completer(std::move(result));
                }
                else
                {
                    completer.setStopped();
                }
            };

            if (sim.choose(2) == 1)
                sim.interleave();

            switch (sim.choose(4))
            {
                case 0: //< The API completes later.
                    break;
                case 1:
                    if (sim.api)
                        sim.callApi(Sim::value);
                    break;
                case 2:
                    if (sim.api)
                        sim.callApi(Sim::stopped);
                    break;
                case 3:
                    sim.api = nullptr;
                    sim.leaveUserCode();
                    throw std::runtime_error("initiate failed");
            }
            sim.leaveUserCode();
        },
        [&sim](const auto& completer) noexcept
        {
            sim.enterUserCode();
            ++sim.onStopCalls;
            sim.check(sim.onStopCalls == 1, "onStop called twice");
            sim.check(sim.initiateCalls == 1, "onStop without initiate");
            if (sim.choose(2) == 1)
                sim.interleave();
            if (sim.onStopCancels)
                completer.setStopped();
            sim.leaveUserCode();
        });

    auto* operation = new auto(stdexec::connect(std::move(sender), SimReceiver{&sim}));
    sim.inStart = true;
    sim.onThread(startOnExecutor ? SimThread::executor : SimThread::main,
        [operation]() { stdexec::start(*operation); });
    sim.inStart = false;
    sim.taskResumed = sim.deliveries > 0;

    for (;;)
    {
        std::vector<std::function<void()>> steps;
        if (sim.executorAlive && !sim.queue.empty())
        {
            steps.push_back([&sim]() { sim.runQueuedCall(); });
        }
        if (!sim.source.stop_requested())
        {
            steps.push_back([&sim]() { sim.requestStop(SimThread::stopper); });
            steps.push_back([&sim]() { sim.requestStop(SimThread::executor); });
        }
        if (sim.api)
        {
            steps.push_back([&sim]() { sim.callApi(Sim::value); });
            steps.push_back([&sim]() { sim.callApi(Sim::stopped); });
            steps.push_back([&sim]() { sim.callApi(Sim::drop); });
        }
        if (sim.executorAlive)
            steps.push_back([&sim]() { sim.executorDies(); });
        const bool canFinish = !sim.executorAlive || sim.queue.empty();
        const int step = sim.choose((int) steps.size() + (canFinish ? 1 : 0));
        if (step == (int) steps.size())
            break;
        steps[step]();
    }

    // A stop that onStop answers must complete the operation without the API's help.
    if (sim.source.stop_requested() && sim.onStopCancels && sim.executorAlive)
        sim.check(sim.deliveries == 1, "stop lost");

    // The API's object dies; then the executor runs what is left.
    if (sim.api)
        sim.callApi(Sim::drop);
    while (sim.executorAlive && !sim.queue.empty())
        sim.runQueuedCall();
    sim.check(sim.deliveries == 1, "not completed once everything ended");
    if (sim.deliveries == 0)
        return sim.violations; //< Leaks the operation and the stop source.

    sim.current = SimThread::main;
    delete operation;
    delete &sim.source;
    sim.check(g_liveSimValues == 0, "a value leaked");
    g_liveSimValues = 0;
    return sim.violations;
}

} // namespace

TEST_F(TaskTest, callbackSenderEveryInterleaving)
{
    // Every order of the operation's events; see Sim for where a thread may stop mid-event.
    ChoiceExplorer explorer;
    int paths = 0;
    std::map<std::string, int> violations;
    do
    {
        ++paths;
        for (const auto& violation: runSimPath(&explorer))
            ++violations[violation];
    } while (explorer.next());

    std::string report;
    for (const auto& [what, count]: violations)
        report += what + ": " + std::to_string(count) + "; ";
    ASSERT_TRUE(violations.empty()) << report << paths << " paths";
    std::printf("Explored %d paths\n", paths);
}

namespace {

/**
 * An AIO object of the test's thread, which its task destroys. Its memory outlives the test, so a
 * use after the destruction is counted. Another thread waits a while before the use chosen by
 * `waitBefore`, as if descheduled there.
 */
struct AioObjectStandIn
{
    enum class Use
    {
        isInSelfAioThread,
        dispatch
    };

    const Use waitBefore;
    const nx::utils::ThreadId threadId = nx::utils::Thread::currentThreadSystemId();
    std::atomic<bool> destroyed{false};
    std::atomic<bool> anotherThreadWaits{false};
    std::atomic<int> usesAfterDestruction{0};

    std::mutex mutex;
    std::condition_variable condition;
    std::deque<nx::MoveOnlyFunc<void()>> posted;

    explicit AioObjectStandIn(Use waitBefore): waitBefore(waitBefore) {}

    bool isInSelfAioThread()
    {
        use(Use::isInSelfAioThread);
        return isOwnThread();
    }

    void dispatch(nx::MoveOnlyFunc<void()> func)
    {
        use(Use::dispatch);
        if (isOwnThread())
            return func();

        const std::lock_guard lock(mutex);
        posted.push_back(std::move(func));
        condition.notify_all();
    }

    /** The loop of its thread: runs the posted calls until `done`. */
    void runPostedUntil(const std::atomic<bool>& done)
    {
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        std::unique_lock lock(mutex);
        while (!done && std::chrono::steady_clock::now() < deadline)
        {
            if (posted.empty())
            {
                condition.wait_for(lock, 10ms);
                continue;
            }
            auto call = std::move(posted.front());
            posted.pop_front();
            lock.unlock();
            call();
            lock.lock();
        }
    }

private:
    bool isOwnThread() const { return threadId == nx::utils::Thread::currentThreadSystemId(); }

    void use(Use what)
    {
        if (what == waitBefore && !isOwnThread())
        {
            anotherThreadWaits = true;
            const auto deadline = std::chrono::steady_clock::now() + 200ms;
            while (!destroyed && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(1ms);
        }
        if (destroyed)
            ++usesAfterDestruction;
    }
};

Task<> completeOnAnotherThreadDuringInitiate(
    AioObjectStandIn* object, std::thread* api, std::atomic<bool>* done)
{
    co_await makeCallbackSender<>(object,
        [object, api](auto completer)
        {
            *api = std::thread([completer]() { completer(); });

            // Returns once the API's thread has stored the completion.
            const auto deadline = std::chrono::steady_clock::now() + 5s;
            while (!object->anotherThreadWaits && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(1ms);
        });

    object->destroyed = true;
    *done = true;
}

} // namespace

TEST_F(TaskTest, completingThreadUsesTheAioObjectOnlyBeforeTheDelivery)
{
    AioObjectStandIn object(AioObjectStandIn::Use::dispatch);
    std::thread api;
    std::atomic<bool> done{false};
    {
        TaskScope scope;
        scope.spawn(completeOnAnotherThreadDuringInitiate(&object, &api, &done));
        object.runPostedUntil(done);
    }
    api.join();

    ASSERT_TRUE(done);
    ASSERT_EQ(0, object.usesAfterDestruction);
}

} // namespace nx::coro::test
