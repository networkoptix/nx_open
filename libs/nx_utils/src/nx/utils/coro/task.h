// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <array>
#include <atomic>
#include <concepts>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QThread>

#include <nx/utils/coro/unfinished_scopes.h>
#include <nx/utils/log/log.h>
#include <nx/utils/move_only_func.h>

#ifndef Q_MOC_RUN
    #include <stdexec/execution.hpp>
#endif

namespace nx::coro {

// A thin layer over C++26 std::execution (P2300) and std::execution::task (P3552), using
// NVIDIA's reference implementation, stdexec, until the standard library provides them.

using StopSource = stdexec::inplace_stop_source;
using StopToken = stdexec::inplace_stop_token;

// After co_await, a coroutine continues on the thread that completed the operation; switch
// threads explicitly, e.g. with resumeOn().
struct TaskEnv
{
    using start_scheduler_type = stdexec::inline_scheduler;
};

/**
 * Coroutine type; a sender. The body starts when the task is co_awaited, spawned into a
 * TaskScope or started by a sender algorithm. On cancellation the awaited operation completes
 * with set_stopped and the coroutine unwinds: locals are destroyed, and no code after the
 * co_await runs, catch blocks included. Unwinding a deep chain of tasks uses stack per level:
 * iterate instead of recursing deeply.
 *
 * A coroutine lambda reads its captures from the lambda object, which must outlive the
 * coroutine. TaskScope::spawn(fn) keeps it alive; a temporary lambda called in place dies at the
 * end of the statement, while its coroutine is suspended.
 */
template<typename T = void>
using Task = stdexec::task<T, TaskEnv>;

[[nodiscard]] inline auto currentStopToken()
{
    return stdexec::read_env(stdexec::get_stop_token);
}

namespace detail {

// An exception escaping a detached task is fatal. Terminates inside a catch block, so that the
// terminate handler can report the exception.
struct TerminateOnError
{
    void operator()(std::exception_ptr exceptionPtr) const noexcept
    {
        try
        {
            std::rethrow_exception(std::move(exceptionPtr));
        }
        catch (...)
        {
            std::terminate();
        }
    }
};

template<typename Executor>
concept AioObjectPointer =
    std::is_pointer_v<Executor> && requires(Executor executor, nx::MoveOnlyFunc<void()> func) {
        executor->dispatch(std::move(func));
        { executor->isInSelfAioThread() } -> std::convertible_to<bool>; //< Only AIO objects.
    };

template<typename Executor>
concept ExecutorValue = !std::is_pointer_v<Executor> && std::copy_constructible<Executor>
    && requires(Executor& executor, nx::MoveOnlyFunc<void()> func) {
           executor.dispatch(std::move(func));
       };

} // namespace detail

/**
 * The thread owning a callback API: a pointer to an AIO object, such as a socket or a timer, or a
 * copyable value, such as an AsyncHandlerExecutor. dispatch(func) must run `func` inline on that
 * thread and queue it there otherwise, and destroy uncalled a call it cannot run because the
 * object is gone.
 */
template<typename Executor>
concept CallbackExecutor = detail::AioObjectPointer<Executor> || detail::ExecutorValue<Executor>;

namespace detail {

// The executor is a copy: running `func` inline may destroy the original.
template<typename Executor>
void dispatchTo(Executor executor, nx::MoveOnlyFunc<void()> func)
{
    if constexpr (std::is_pointer_v<Executor>)
        executor->dispatch(std::move(func));
    else
        executor.dispatch(std::move(func));
}

/**
 * Executor of a CallbackSender made without one: runs each call on the dispatching thread. The
 * operation lets one thread at a time handle its events, so its calls still never overlap.
 */
struct InlineExecutor
{
    void dispatch(nx::MoveOnlyFunc<void()> func) const noexcept { func(); }
};

/** A call for an executor; `onDropped` runs instead if the executor destroys it uncalled. */
template<typename Run, typename OnDropped>
class ExecutorCall
{
public:
    ExecutorCall(Run run, OnDropped onDropped):
        m_run(std::move(run)),
        m_onDropped(std::move(onDropped))
    {
    }

    ExecutorCall(ExecutorCall&& other) noexcept:
        m_run(std::move(other.m_run)),
        m_onDropped(std::move(other.m_onDropped)),
        m_pending(std::exchange(other.m_pending, false))
    {
    }

    ExecutorCall& operator=(ExecutorCall&&) = delete;

    ~ExecutorCall()
    {
        if (m_pending)
            m_onDropped();
    }

    void operator()()
    {
        m_pending = false;
        m_run();
    }

private:
    Run m_run;
    OnDropped m_onDropped;
    bool m_pending = true;
};

} // namespace detail

/**
 * Turns a callback API into a sender. Create it with makeCallbackSender():
 * <pre><code>
 * const int result = co_await makeCallbackSender<int>(
 *     &api, //< The executor: the thread of api's callbacks.
 *     [&api](auto completer) { api.requestAsync(completer); },
 *     [&api](const auto& completer) { api.cancelSync(); completer.setStopped(); });
 * </code></pre>
 *
 * `initiate`, `onStop` and the completion run on the executor's thread, one at a time, so onStop
 * may cancel synchronously. Except: a stop requested before start() completes inside start(),
 * and if the executor is gone, the operation completes with set_stopped on the thread that
 * discarded the call, so no code after the co_await runs off the executor's thread.
 * Without an executor the calls still never overlap; each runs on the thread that triggers it, or
 * on the thread already running another one.
 *
 * The operation completes once, by the first of:
 * - completer(values...): set_value;
 * - completer.setStopped(), usually from onStop (the default onStop only calls it): set_stopped;
 * - the last Completer copy destroyed, i.e. the API dropped the callback: set_stopped;
 * - `initiate` throwing: set_error;
 * - stop requested before `initiate` ran: set_stopped, without initiating;
 * - the executor discarding the start: set_stopped, without initiating;
 * - the executor discarding the delivery of a completion: set_stopped, the result discarded.
 *
 * A value or an error not delivered yet when stop is requested is discarded, and the operation
 * completes with set_stopped instead: no code after the co_await runs once the task is being
 * stopped, catch blocks included.
 *
 * A completion reported inside `initiate` or `onStop` is delivered after it returns. onStop is
 * not called after the completion, and is noexcept: nothing could receive its exception. Calls on
 * a Completer after the completion do nothing. `initiate` and `onStop` are destroyed before the
 * completion is delivered.
 */
template<typename Executor, typename Initiate, typename OnStop, typename... Values>
struct CallbackSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(Values...),
        stdexec::set_error_t(std::exception_ptr),
        stdexec::set_stopped_t()>;

    Executor executor;
    Initiate initiate;
    OnStop onStop;

    template<typename Receiver>
    struct Operation
    {
        using operation_state_concept = stdexec::operation_state_t;

        struct State;

        class Completer
        {
        public:
            explicit Completer(std::shared_ptr<State> state): m_state(std::move(state))
            {
                m_state->completerCount.fetch_add(1, std::memory_order_relaxed);
            }

            Completer(const Completer& other): Completer(other.m_state) {}
            Completer(Completer&& other) noexcept = default;
            Completer& operator=(const Completer&) = delete;
            Completer& operator=(Completer&&) = delete;

            // The last copy completes with set_stopped, or the coroutine could wait forever.
            ~Completer()
            {
                if (m_state
                    && m_state->completerCount.fetch_sub(1, std::memory_order_acq_rel) == 1)
                    m_state->complete([](auto& result) { result.template emplace<Stopped>(); });
            }

            void operator()(Values... values) const
            {
                m_state->complete([&](auto& result)
                    { result.template emplace<std::tuple<Values...>>(std::move(values)...); });
            }

            void setStopped() const
            {
                m_state->complete([](auto& result) { result.template emplace<Stopped>(); });
            }

        private:
            std::shared_ptr<State> m_state;
        };

        // Runs on the stopping thread: records the stop and dispatches run() to the executor.
        // Registered in start(), so that a stop requested on the executor's thread reaches an
        // operation whose start call is still queued there.
        struct StopHandler
        {
            State* state;

            void operator()() noexcept
            {
                bool registered = false;
                {
                    const std::lock_guard lock(state->mutex);
                    state->stopPending = true;
                    registered = state->registered;
                }

                // Fired while start() is still registering it: the callback is already listed by
                // the stop source, but `registration` is not engaged yet, so a delivery here could
                // not unregister it, and it would outlive a source the unwinding task destroys.
                // start()'s own call handles the stop instead.
                if (registered)
                    state->dispatch(State::kStopCall);
            }
        };

        using StopToken = stdexec::stop_token_of_t<stdexec::env_of_t<Receiver>>;
        using StopRegistration = StopToken::template callback_type<StopHandler>;

        struct Stopped
        {
        };

        /**
         * Every event (start, stop, completion, a discarded call) is one critical section under
         * `mutex`; `initiate`, `onStop` and the delivery run outside it. A result is moved in and
         * out under it, so a stop request waits while a completing thread stores its result. Each
         * event happens at most once and dispatches run() with its own call, made when connected,
         * so that running it inline does not allocate.
         */
        struct State
        {
            static_assert(std::is_nothrow_invocable_v<OnStop&, const Completer&>,
                "onStop must be noexcept: nothing could receive its exception");

            enum Call
            {
                kStartCall,
                kStopCall,
                kCompletionCall,
                kCallCount
            };

            using Result =
                std::variant<std::monostate, Stopped, std::tuple<Values...>, std::exception_ptr>;

            State(Receiver&& receiver, Executor executor, Initiate initiate, OnStop onStop):
                receiver(std::move(receiver)),
                executor(std::move(executor)),
                initiate(std::move(initiate)),
                onStop(std::move(onStop))
            {
            }

            void makeCalls(const std::weak_ptr<State>& weakState)
            {
                // Weak: the State owns the calls, so a strong pointer would be a cycle. The State
                // lives until delivery, after which a call has nothing to do.
                for (int i = 0; i < kCallCount; ++i)
                {
                    calls[i] = detail::ExecutorCall(
                        [weakState, call = Call(i)]()
                        {
                            if (const auto state = weakState.lock())
                                state->run(state, call);
                        },
                        [weakState, call = Call(i)]()
                        {
                            if (const auto state = weakState.lock())
                                state->runDropped(call);
                        });
                }
            }

            // Any thread.
            void dispatch(Call call) noexcept
            {
                detail::dispatchTo(executor, std::move(calls[call]));
            }

            // Any thread. Stores the first completion and dispatches its call; a later one, also
            // one after the delivery, does nothing. The result is delivered once that call runs,
            // or is discarded: this thread uses the executor, which the task may destroy once
            // resumed, until then.
            template<typename Store>
            void complete(Store store) noexcept
            {
                {
                    const std::lock_guard lock(mutex);
                    if (delivered || result.index() != 0)
                        return;

                    store(result);
                }
                dispatch(kCompletionCall);
            }

            // On the executor's thread. One thread at a time runs `initiate` or `onStop`; an event
            // arriving meanwhile is handled by that thread when the code returns.
            void run(const std::shared_ptr<State>& self, Call call) noexcept
            {
                for (;;)
                {
                    enum class Next
                    {
                        initiate,
                        stop,
                        deliver
                    };

                    Next next;
                    {
                        const std::lock_guard lock(mutex);
                        if (call == kCompletionCall)
                            deliverable = true;
                        if (busy || delivered)
                            return;

                        if (!initiated && stopPending)
                        {
                            // Nothing initiated, nothing to cancel; no Completer exists yet.
                            initiated = true;
                            stopPending = false;
                            result.template emplace<Stopped>();
                            deliverable = true;
                        }

                        if (!initiated)
                        {
                            initiated = true;
                            next = Next::initiate;
                        }
                        else if (result.index() != 0)
                        {
                            if (!deliverable)
                                return; //< Its completion call delivers it.
                            next = Next::deliver;
                        }
                        else if (stopPending)
                        {
                            stopPending = false;
                            next = Next::stop;
                        }
                        else
                        {
                            return;
                        }

                        if (next == Next::deliver)
                            delivered = true;
                        else
                            busy = true;
                    }

                    if (next == Next::deliver)
                        return deliver();

                    if (next == Next::initiate)
                        initiateOnce(self);
                    else
                        (*onStop)(Completer(self));

                    const std::lock_guard lock(mutex);
                    busy = false;
                }
            }

            void initiateOnce(const std::shared_ptr<State>& self) noexcept
            {
                // Alive across the catch: dropping it first would complete with set_stopped.
                const Completer completer(self);
                try
                {
                    (*initiate)(completer);
                }
                catch (...)
                {
                    complete([error = std::current_exception()](auto& result)
                        { result.template emplace<std::exception_ptr>(error); });
                }
            }

            // Instead of run(), on the discarding thread, when the executor is gone: completes
            // with set_stopped without calling `initiate` or `onStop`.
            void runDropped(Call call) noexcept
            {
                {
                    const std::lock_guard lock(mutex);
                    if (call == kCompletionCall)
                        deliverable = true;
                    if (busy || delivered)
                        return; //< The thread running user code delivers when it returns.

                    if (!initiated)
                    {
                        // No Completer exists yet.
                        initiated = true;
                        result.template emplace<Stopped>();
                        deliverable = true;
                    }

                    if (result.index() == 0 || !deliverable)
                        return; //< The API or the completion call completes it.

                    delivered = true;
                }
                deliver(/*discard*/ true);
            }

            // Once, after `delivered` was set: no `initiate` or `onStop` runs anymore. Delivers a
            // value or an error unless `discard` or stop is requested.
            void deliver(bool discard = false) noexcept
            {
                registration.reset();
                initiate.reset();
                onStop.reset();

                // Taken out of this State: it could hold a Completer, and so this State.
                std::optional<Result> taken;
                {
                    const std::lock_guard lock(mutex);
                    taken.emplace(std::move(result));
                    result.template emplace<std::monostate>();
                }

                discard = discard
                    || stdexec::get_stop_token(stdexec::get_env(receiver)).stop_requested();

                if (auto* error = std::get_if<std::exception_ptr>(&*taken); error && !discard)
                    return stdexec::set_error(std::move(receiver), std::move(*error));

                auto* value = std::get_if<std::tuple<Values...>>(&*taken);
                if (!value || discard)
                {
                    taken.reset(); //< Discarded before the task unwinds.
                    return stdexec::set_stopped(std::move(receiver));
                }

                std::apply([this](Values&... values)
                    { stdexec::set_value(std::move(receiver), std::move(values)...); },
                    *value);
            }

            Receiver receiver;
            Executor executor;
            std::optional<Initiate> initiate;
            std::optional<OnStop> onStop;

            std::array<nx::MoveOnlyFunc<void()>, kCallCount> calls; //< Each dispatched once.
            std::optional<StopRegistration> registration;

            std::atomic<int> completerCount{0};

            std::mutex mutex; //< Guards the members below.
            Result result; //< The first completion: a value, set_stopped or an error.
            bool initiated = false;
            bool stopPending = false; //< Requested and not handled yet.
            bool registered = false; //< `registration` is engaged.
            bool busy = false; //< `initiate` or `onStop` is running.
            bool deliverable = false; //< `result` was made here, or its call ran or was discarded.
            bool delivered = false;
        };

        Operation(Executor executor, Initiate initiate, OnStop onStop, Receiver&& receiver):
            m_state(std::make_shared<State>(
                std::move(receiver), std::move(executor), std::move(initiate), std::move(onStop)))
        {
            m_state->makeCalls(m_state);
        }

        Operation(const Operation&) = delete;
        Operation& operator=(const Operation&) = delete;

        void start() & noexcept
        {
            if (stdexec::get_stop_token(stdexec::get_env(m_state->receiver)).stop_requested())
            {
                stdexec::set_stopped(std::move(m_state->receiver));
                return;
            }

            // May complete inline and destroy `this`: only the local is used afterwards.
            const auto state = m_state;

            state->registration.emplace(stdexec::get_stop_token(stdexec::get_env(state->receiver)),
                StopHandler{state.get()});
            {
                const std::lock_guard lock(state->mutex);
                state->registered = true;
            }
            state->dispatch(State::kStartCall);
        }

        std::shared_ptr<State> m_state;
    };

    template<stdexec::receiver Receiver>
    auto connect(Receiver receiver) && -> Operation<Receiver>
    {
        return {std::move(executor), std::move(initiate), std::move(onStop), std::move(receiver)};
    }
};

namespace detail {

template<typename... Args>
struct ArgList
{
};

template<typename Method>
struct IsConstCallOperator: std::false_type
{
};

// MSVC deduces no `noexcept(bool)` in a partial specialization, so both cases are spelled out.
template<typename R, typename C, typename... Args>
struct IsConstCallOperator<R (C::*)(Args...) const>: std::true_type
{
    using Parameters = ArgList<Args...>;
};

template<typename R, typename C, typename... Args>
struct IsConstCallOperator<R (C::*)(Args...) const noexcept>: std::true_type
{
    using Parameters = ArgList<Args...>;
};

/** A lambda neither generic nor mutable: its parameters can be read from its call operator. */
template<typename Fn>
consteval bool isPlainLambda()
{
    if constexpr (requires { &Fn::operator(); })
        return IsConstCallOperator<decltype(&Fn::operator())>::value;
    else
        return false;
}

struct DefaultOnStop
{
    template<typename Completer>
    void operator()(const Completer& completer) const noexcept
    {
        completer.setStopped();
    }
};

struct ForwardStopRequest
{
    StopSource* source;

    void operator()() const noexcept { source->request_stop(); }
};

/** Runs `sender`, cancelled by `source` as well, which it keeps alive. */
template<typename Sender>
Task<> stopOnSource(Sender sender, std::shared_ptr<StopSource> source)
{
    // Outlives the callbacks, which may be running on another thread.
    StopSource relay;

    const StopToken::callback_type<ForwardStopRequest> onSource(
        source->get_token(), ForwardStopRequest{&relay});
    const StopToken::callback_type<ForwardStopRequest> onTaskStop(
        co_await currentStopToken(), ForwardStopRequest{&relay});

    co_await stdexec::write_env(
        std::move(sender), stdexec::prop{stdexec::get_stop_token, relay.get_token()});
}

/**
 * A started sender nobody waits for; deletes itself when the sender completes, terminates on an
 * error. The start scheduler is there because counting_scope::join() requires one.
 */
template<typename Sender>
struct DetachedOperation
{
    struct Receiver
    {
        using receiver_concept = stdexec::receiver_t;

        DetachedOperation* owner;

        void set_value() && noexcept { delete owner; }
        void set_stopped() && noexcept { delete owner; }
        void set_error(std::exception_ptr error) && noexcept
        {
            TerminateOnError{}(std::move(error));
        }

        [[nodiscard]] auto get_env() const noexcept
        {
            return stdexec::prop{stdexec::get_start_scheduler, stdexec::inline_scheduler{}};
        }
    };

    stdexec::connect_result_t<Sender, Receiver> operation;

    explicit DetachedOperation(Sender&& sender):
        operation(stdexec::connect(std::move(sender), Receiver{this}))
    {
    }
};

/** Like exec::start_detached. */
template<typename Sender>
void startDetached(Sender sender)
{
    auto* detached = new DetachedOperation<Sender>(std::move(sender));
    stdexec::start(detached->operation);
}

} // namespace detail

template<typename... Values,
    CallbackExecutor Executor,
    typename Initiate,
    typename OnStop = detail::DefaultOnStop>
[[nodiscard]] auto makeCallbackSender(Executor executor, Initiate initiate, OnStop onStop = {})
{
    return CallbackSender<Executor, Initiate, OnStop, Values...>{
        std::move(executor), std::move(initiate), std::move(onStop)};
}

/** For an API with no thread of its own; see CallbackSender. */
template<typename... Values, typename Initiate, typename OnStop = detail::DefaultOnStop>
    requires(!CallbackExecutor<Initiate>)
[[nodiscard]] auto makeCallbackSender(Initiate initiate, OnStop onStop = {})
{
    return makeCallbackSender<Values...>(
        detail::InlineExecutor(), std::move(initiate), std::move(onStop));
}

/**
 * Owns spawned tasks. Destroying it, or close(), cancels them and returns at once: no thread waits
 * for a task. Declare it as its owner's last member.
 *
 * Once cancelled, a task runs no code after its co_await, except where it turns the stop into a
 * value (e.g. stdexec::stopped_as_optional); it unwinds on the thread that completes the awaited
 * operation, inside close() if that is the closing thread, or later from that thread's queue if
 * the completion is queued there already. A task step already running on another thread, a stop
 * turned into a value, and `onDone` of a task ending on another thread run after close() returns:
 * whatever they use must be kept alive by the scope, see close(keepAlive). An owner whose tasks
 * run only on the thread that destroys it needs nothing more. Only a task whose result is already
 * queued on that thread finishes later, after the owner is gone: its local variables must not
 * touch the owner when they are destroyed. A closed scope whose tasks never finish is counted by
 * unfinishedTaskScopeCount().
 *
 * An exception escaping a spawned task terminates the process.
 */
class TaskScope
{
public:
    TaskScope() = default;

    ~TaskScope() { close(); }

    TaskScope(const TaskScope&) = delete;
    TaskScope& operator=(const TaskScope&) = delete;

    void spawn(Task<> task)
    {
        spawn(std::move(task), []() noexcept {});
    }

    /**
     * Spawns the coroutine lambda `fn`, uncalled, and keeps it alive while its coroutine runs:
     * <pre><code>
     * m_taskScope.spawn([this]() -> nx::coro::Task<> { co_await refresh(); });
     * </code></pre>
     */
    template<typename Fn>
        requires std::same_as<std::invoke_result_t<Fn&>, Task<>>
    void spawn(Fn fn)
    {
        // A coroutine parameter lives in the coroutine frame.
        spawn(
            [](Fn fn) -> Task<>
            {
                co_await fn();
            }(std::move(fn)));
    }

    /** Also cancelled by `extraStopSource`, which the task keeps alive. */
    void spawn(Task<> task, std::shared_ptr<StopSource> extraStopSource)
    {
        spawn(detail::stopOnSource(std::move(task), std::move(extraStopSource)), []() noexcept {});
    }

    /**
     * Passes the task's result to `onDone`, on the completing thread, possibly inside this call;
     * if the task is cancelled, `onDone` is destroyed uncalled. `onDone` may destroy the scope's
     * owner. A task ending on another thread may call it after the scope and its owner are gone.
     * It is noexcept: nothing could receive its exception.
     */
    template<typename T, typename OnDone>
        requires(std::is_void_v<T> ? std::invocable<OnDone&> : std::invocable<OnDone&, T>)
    void spawn(Task<T> task, OnDone onDone)
    {
        static_assert(std::is_void_v<T>
                ? std::is_nothrow_invocable_v<OnDone&>
                : std::is_nothrow_invocable_v<OnDone&, T>,
            "onDone must be noexcept: nothing could receive its exception");

        if (m_core->closed)
            return;

        auto association = m_core->scope.get_token().try_associate();
        if (!association)
            return;

        Core::startAssociated(
            m_core.get(), std::move(task), std::move(onDone), std::move(association));
    }

    /**
     * Connects `signal` of `sender` to a slot spawning the coroutine lambda `fn` into this scope,
     * and returns the connection:
     * <pre><code>
     * m_taskScope.connect(m_button, &QPushButton::clicked, this,
     *     [this]() -> nx::coro::Task<>
     *     {
     *         m_button->setEnabled(false);
     *         co_await nx::coro::qtTimer(1s); //< Continues on the application's thread.
     *         m_button->setEnabled(true); //< `this` is alive: the scope stops the task first.
     *     });
     * </code></pre>
     * As with QObject::connect(), the slot runs on the thread of `context`, queued there from
     * another thread, and not once `context` is destroyed. So the coroutine starts on that
     * thread: destroy the scope there, e.g. as a member of `context`. close() disconnects the
     * slot. `fn` must be neither generic nor mutable, and take signal arguments by value; all
     * three are checked at compile time.
     */
    template<typename Sender, typename Signal, typename Fn>
    QMetaObject::Connection connect(
        const Sender* sender, Signal signal, const QObject* context, Fn fn)
    {
        static_assert(detail::isPlainLambda<Fn>(),
            "connect() needs a lambda with explicitly typed parameters that is not mutable");

        NX_ASSERT(context, "connect() needs a context: the thread its slot runs on");
        auto connection = QObject::connect(sender,
            signal,
            context,
            makeSlot(std::move(fn),
                typename detail::IsConstCallOperator<decltype(&Fn::operator())>::Parameters{}));

        const std::lock_guard lock(m_mutex);
        if (m_core->closed)
        {
            QObject::disconnect(connection); //< close() has taken the list already.
            return connection;
        }

        std::erase_if(m_connections, [](const auto& c) { return !c.connection; }); //< Gone.
        m_connections.push_back({connection, context});
        return connection;
    }

    /** Requests cancellation of all spawned tasks, also of those spawned afterwards. */
    void requestStop() noexcept { m_core->scope.request_stop(); }

    /** Cancels the tasks and returns; spawning afterwards does nothing. */
    void close() noexcept
    {
        close([]() noexcept {});
    }

    /**
     * Like close(); `keepAlive` is destroyed once the tasks have finished, on the thread finishing
     * the last, possibly inside this call. Pass what the tasks use, such as the owner's private
     * part holding this scope.
     */
    template<typename KeepAlive>
    void close(KeepAlive keepAlive) noexcept
    {
        // A stopped task may destroy the owner, and this object, inside request_stop().
        std::shared_ptr<Core> core = m_core;

        if (!core->closed.exchange(true))
        {
            detail::taskScopeClosed();

            // A slot that has not taken its association yet starts no task afterwards.
            {
                const std::lock_guard lock(m_slotTarget->mutex);
                m_slotTarget->core = nullptr;
            }
            decltype(m_connections) connections;
            {
                const std::lock_guard lock(m_mutex);
                std::swap(connections, m_connections);
            }
            for (const auto& [connection, context]: connections)
            {
                // Elsewhere, a slot could start a coroutine there while the owner is destroyed. A
                // thread that has finished runs no slot.
                NX_ASSERT(!connection || !context || context->thread() == QThread::currentThread()
                        || !context->thread() || !context->thread()->isRunning(),
                    "A TaskScope is closed on another thread than a connect() context's");
                QObject::disconnect(connection);
            }

            core->scope.close(); //< Also a spawn() racing this one adds no task.
            core->scope.request_stop();
        }

        // The scope's state stays alive until the join completes; `keepAlive` goes first.
        detail::startDetached(core->scope.join()
            | stdexec::then(
                [core,
                    keepAlive = std::optional<KeepAlive>(std::move(keepAlive))]() mutable noexcept
                {
                    keepAlive.reset();
                    if (!core->finished.exchange(true))
                        detail::closedTaskScopeFinished();
                    core.reset();
                }));
    }

    /** Closes the scope, see close(), and returns a sender completing once the tasks finish. */
    [[nodiscard]] auto join()
    {
        std::shared_ptr<Core> core = m_core; //< close() may destroy this object.
        close();
        return stdexec::let_value(stdexec::just(std::move(core)),
            [](const std::shared_ptr<Core>& core) { return core->scope.join(); });
    }

    size_t pendingTaskCount() const { return m_core->pendingTasks; }

private:
    using Association =
        decltype(std::declval<stdexec::counting_scope&>().get_token().try_associate());

    /** What the tasks use, alive until the scope's join completes. */
    struct Core
    {
        stdexec::counting_scope scope;
        std::atomic<bool> closed = false;
        std::atomic<bool> finished = false; //< Closed, and its tasks have finished.

        std::atomic<size_t> pendingTasks = 0;

        template<typename T, typename OnDone>
        static void startAssociated(
            Core* core, Task<T> task, OnDone onDone, Association association)
        {
            auto spawned = std::make_unique<SpawnedTask<T, OnDone>>(
                core, std::move(task), std::move(onDone), std::move(association));

            ++core->pendingTasks;
            stdexec::start(spawned.release()->operation);
        }
    };

    /** The operation of a spawned task; deletes itself on completion. */
    template<typename T, typename OnDone>
    struct SpawnedTask
    {
        using Result = std::conditional_t<std::is_void_v<T>, std::monostate, T>;
        using Sender = decltype(std::declval<stdexec::counting_scope&>().get_token().wrap(
            std::declval<Task<T>>()));

        struct Receiver
        {
            using receiver_concept = stdexec::receiver_t;

            SpawnedTask* self;

            struct Env
            {
                auto query(stdexec::get_start_scheduler_t) const noexcept
                {
                    return stdexec::inline_scheduler{};
                }
            };

            template<typename... Values>
            void set_value(Values&&... values) && noexcept
            {
                self->complete(
                    std::optional<Result>(std::in_place, std::forward<Values>(values)...));
            }

            void set_stopped() && noexcept { self->complete(std::nullopt); }

            void set_error(std::exception_ptr error) && noexcept
            {
                detail::TerminateOnError{}(std::move(error));
            }

            [[nodiscard]] Env get_env() const noexcept { return {}; }
        };

        SpawnedTask(Core* core, Task<T> task, OnDone onDone, Association association):
            core(core),
            onDone(std::move(onDone)),
            association(std::move(association)),
            operation(
                stdexec::connect(core->scope.get_token().wrap(std::move(task)), Receiver{this}))
        {
        }

        void complete(std::optional<Result> result) noexcept
        {
            std::optional<OnDone> handler(std::move(onDone));
            Association held = std::move(association);
            Core* const owner = core;

            delete this; //< The coroutine frame is gone already, destroyed before the completion.

            // Still associated with the scope; the handler may destroy the scope's owner.
            if (result)
            {
                if constexpr (std::is_void_v<T>)
                    (*handler)();
                else
                    (*handler)(std::move(*result));
            }
            handler.reset();
            result.reset();

            --owner->pendingTasks;
            held = {}; //< Last: the scope's state may be destroyed inside.
        }

        Core* const core;
        OnDone onDone;
        Association association;
        stdexec::connect_result_t<Sender, Receiver> operation;
    };

    const std::shared_ptr<Core> m_core = std::make_shared<Core>();

    /** What the slots of connect() start tasks in, until close() clears it. */
    struct SlotTarget
    {
        explicit SlotTarget(Core* core): core(core) {}

        std::mutex mutex;
        Core* core;
    };

    // A slot with the lambda's parameters, so that Qt matches it against the signal. Each
    // coroutine shares ownership of `fn`, whose captures it reads: the connection holding the slot
    // may be removed while the coroutine runs.
    template<typename Fn, typename... Args>
    auto makeSlot(Fn fn, detail::ArgList<Args...>)
    {
        static_assert((!std::is_reference_v<Args> && ...),
            "connect() lambdas take signal arguments by value: "
            "the coroutine outlives the emission");

        return
            [target = m_slotTarget, fn = std::make_shared<const Fn>(std::move(fn))](Args... args)
        {
            // close() clears the target under the lock. Under it the slot only takes an
            // association, which keeps the scope's state alive; the task starts once the lock is
            // released, so no user code runs under it.
            std::unique_lock lock(target->mutex);
            Core* const core = target->core;
            if (!core)
                return;

            auto association = core->scope.get_token().try_associate();
            lock.unlock();
            if (!association)
                return;

            Core::startAssociated(
                core,
                [](std::shared_ptr<const Fn> fn, Args... args) -> Task<>
                {
                    co_await (*fn)(std::move(args)...);
                }(fn, std::move(args)...),
                []() noexcept {},
                std::move(association));
        };
    }

    const std::shared_ptr<SlotTarget> m_slotTarget = std::make_shared<SlotTarget>(m_core.get());

    mutable std::mutex m_mutex;
    struct Connected
    {
        QMetaObject::Connection connection;
        QPointer<const QObject> context;
    };
    std::vector<Connected> m_connections; //< Of connect().
};

} // namespace nx::coro
