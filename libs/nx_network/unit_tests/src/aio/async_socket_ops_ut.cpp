// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

#include <nx/network/aio/aio_service.h>
#include <nx/network/aio/async_socket_ops.h>
#include <nx/network/socket_global.h>
#include <nx/network/system_socket.h>
#include <nx/utils/coro/task.h>

namespace ex = stdexec;

namespace nx::network::aio::async::test {

using namespace std::chrono_literals; //< Not in a function: MSVC misses it in generic lambdas.

namespace {

// Coroutines below use EXPECT_*: ASSERT_* expands to `return`, which a coroutine cannot use.

std::pair<std::unique_ptr<AbstractStreamSocket>, std::unique_ptr<AbstractStreamSocket>>
    makeConnectedTcpPair()
{
    auto server = std::make_unique<TCPServerSocket>(AF_INET);
    NX_CRITICAL(server->setRecvTimeout(10'000));
    NX_CRITICAL(server->bind(SocketAddress::anyPrivateAddress));
    NX_CRITICAL(server->listen());

    auto client = std::make_unique<TCPSocket>(AF_INET);
    NX_CRITICAL(client->connect(server->getLocalAddress(), std::chrono::seconds(10)));
    auto accepted = server->accept();
    NX_CRITICAL(accepted);

    NX_CRITICAL(client->setNonBlockingMode(true));
    NX_CRITICAL(accepted->setNonBlockingMode(true));
    return {std::move(client), std::move(accepted)};
}

/** Blocks until previously initiated calls queued to the socket's AIO thread have executed. */
void waitUntilSocketQueueDrained(AbstractStreamSocket* socket)
{
    std::promise<void> executed;
    socket->getAioThread()->post(nullptr, [&executed]() { executed.set_value(); });
    executed.get_future().wait();
}

// Bounded, so that a lost completion fails the test instead of hanging the wait for the join.
template<typename T>
[[nodiscard]] bool readyInTime(const std::future<T>& future)
{
    return future.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
}

bool waitFor(const std::atomic<bool>& flag, std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!flag && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    return flag;
}

AbstractAioThread* aioThreadOtherThan(AbstractAioThread* thread)
{
    auto& aioService = SocketGlobals::aioService();
    for (int i = 0; i < 100; ++i)
    {
        if (auto* other = aioService.getRandomAioThread(); other != thread)
            return other;
    }
    return thread; //< Single-thread AIO pool; the tests stay valid, just less strict.
}

struct CancelProbe
{
    std::atomic<AbstractAioThread*> stoppedOnThread{nullptr};
    std::atomic<bool> valueDelivered{false};
    std::promise<void> completed;
};

/**
 * Awaits one read, recording which completion channel fired and, for a stop, the thread, then
 * finishes normally: then/upon_stopped fold both channels into set_value(), so cancellation does
 * not unwind the task and the probe promise is always fulfilled.
 */
nx::coro::Task<void> readUntilStopped(
    AbstractStreamSocket* socket, nx::Buffer* buffer, CancelProbe* probe)
{
    co_await (readSome(socket, buffer)
        | ex::then([probe](SystemError::ErrorCode, std::size_t) noexcept
            { probe->valueDelivered = true; })
        | ex::upon_stopped([probe]() noexcept
            { probe->stoppedOnThread = SocketGlobals::aioService().getCurrentAioThread(); }));

    probe->completed.set_value();
}

nx::coro::Task<void> echoRoundTrip(std::promise<void>* done)
{
    // Every I/O object is owned by this coroutine frame, and all are bound to one AIO thread: the
    // frame ends on that thread, so it destroys each one on its own thread, with no handler of
    // another still running. On stop, the I/O is cancelled before the frame unwinds, so no
    // pleaseStop() is needed.
    auto server = std::make_unique<TCPServerSocket>(AF_INET);
    EXPECT_TRUE(server->setNonBlockingMode(true));
    EXPECT_TRUE(server->bind(SocketAddress::anyPrivateAddress));
    EXPECT_TRUE(server->listen());

    auto client = std::make_unique<TCPSocket>(AF_INET);
    client->bindToAioThread(server->getAioThread());
    EXPECT_TRUE(client->setNonBlockingMode(true));

    const auto connectError = co_await connect(client.get(), server->getLocalAddress());
    EXPECT_EQ(SystemError::noError, connectError);

    auto [acceptError, accepted] = co_await accept(server.get());
    EXPECT_EQ(SystemError::noError, acceptError);
    EXPECT_TRUE(accepted != nullptr);
    if (!accepted)
    {
        done->set_value();
        co_return;
    }
    accepted->bindToAioThread(server->getAioThread()); //< Accepted on any AIO thread.
    EXPECT_TRUE(accepted->setNonBlockingMode(true));

    const nx::Buffer request("ping");
    auto [sendError, bytesSent] = co_await send(client.get(), &request);
    EXPECT_EQ(SystemError::noError, sendError);
    EXPECT_EQ(request.size(), bytesSent);

    nx::Buffer received;
    received.reserve(64);
    auto [readError, bytesRead] = co_await readSome(accepted.get(), &received);
    EXPECT_EQ(SystemError::noError, readError);
    EXPECT_EQ(request, received);

    auto [echoSendError, echoBytesSent] = co_await send(accepted.get(), &received);
    EXPECT_EQ(SystemError::noError, echoSendError);

    nx::Buffer echoed;
    echoed.reserve(64);
    auto [echoReadError, echoBytesRead] = co_await readSome(client.get(), &echoed);
    EXPECT_EQ(SystemError::noError, echoReadError);
    EXPECT_EQ(request, echoed);
    EXPECT_TRUE(server->isInSelfAioThread());

    done->set_value();
}

nx::coro::Task<void> sleepBriefly(std::promise<AbstractAioThread*>* completedOn)
{
    Timer timer;
    co_await resumeAfter(&timer, std::chrono::milliseconds(1));

    // The frame unwinds on the timer's AIO thread, where ~Timer is legal inline.
    completedOn->set_value(timer.isInSelfAioThread() ? timer.getAioThread() : nullptr);
}

nx::coro::Task<void> sleepUntilStopped(CancelProbe* probe)
{
    Timer timer;
    co_await (resumeAfter(&timer, std::chrono::hours(1))
        | ex::upon_stopped([probe]() noexcept
            { probe->stoppedOnThread = SocketGlobals::aioService().getCurrentAioThread(); }));

    probe->completed.set_value();
}

} // namespace

TEST(AsyncSocketOps, echo_round_trip_with_frame_owned_sockets)
{
    std::promise<void> done;

    nx::coro::TaskScope scope;
    scope.spawn(echoRoundTrip(&done));

    ASSERT_TRUE(readyInTime(done.get_future()));
    stdexec::sync_wait(scope.join());
}

TEST(AsyncSocketOps, resume_after_completes_on_timer_thread)
{
    std::promise<AbstractAioThread*> completedOn;

    nx::coro::TaskScope scope;
    scope.spawn(sleepBriefly(&completedOn));

    auto future = completedOn.get_future();
    ASSERT_TRUE(readyInTime(future));
    EXPECT_TRUE(future.get() != nullptr);
    stdexec::sync_wait(scope.join());
}

TEST(AsyncSocketOps, cancel_from_socket_aio_thread_completes_inline)
{
    auto [client, accepted] = makeConnectedTcpPair();
    nx::Buffer buffer;
    buffer.reserve(64);
    CancelProbe probe;

    nx::coro::TaskScope scope;
    scope.spawn(readUntilStopped(client.get(), &buffer, &probe));

    auto* socketThread = client->getAioThread();
    std::promise<void> stopExecuted;
    bool drainedInline = false;
    socketThread->post(nullptr,
        [&scope, &drainedInline, &stopExecuted]()
        {
            scope.requestStop();
            // The same-thread stop path cancels synchronously and completes inline, so the
            // task has finished before requestStop() returned.
            drainedInline = scope.pendingTaskCount() == 0;
            stopExecuted.set_value();
        });
    ASSERT_TRUE(readyInTime(stopExecuted.get_future()));

    ASSERT_TRUE(readyInTime(probe.completed.get_future()));
    EXPECT_TRUE(drainedInline);
    EXPECT_FALSE(probe.valueDelivered);
    EXPECT_EQ(socketThread, probe.stoppedOnThread.load());
    stdexec::sync_wait(scope.join());
}

TEST(AsyncSocketOps, cancel_from_foreign_thread_completes_on_socket_thread)
{
    auto [client, accepted] = makeConnectedTcpPair();
    nx::Buffer buffer;
    buffer.reserve(64);
    CancelProbe probe;

    nx::coro::TaskScope scope;
    scope.spawn(readUntilStopped(client.get(), &buffer, &probe));
    waitUntilSocketQueueDrained(client.get()); //< The read is now actually pending.

    scope.requestStop(); //< This thread is not an AIO thread: the async cancel path.

    ASSERT_TRUE(readyInTime(probe.completed.get_future()));
    EXPECT_FALSE(probe.valueDelivered);
    EXPECT_EQ(client->getAioThread(), probe.stoppedOnThread.load());
    stdexec::sync_wait(scope.join());
}

TEST(AsyncSocketOps, close_stops_reads_pending_on_two_aio_threads)
{
    auto [clientA, acceptedA] = makeConnectedTcpPair();
    auto [clientB, acceptedB] = makeConnectedTcpPair();
    clientB->bindToAioThread(aioThreadOtherThan(clientA->getAioThread()));

    nx::Buffer bufferA;
    bufferA.reserve(64);
    nx::Buffer bufferB;
    bufferB.reserve(64);
    CancelProbe probeA;
    CancelProbe probeB;

    nx::coro::TaskScope scope;
    scope.spawn(readUntilStopped(clientA.get(), &bufferA, &probeA));
    scope.spawn(readUntilStopped(clientB.get(), &bufferB, &probeB));
    waitUntilSocketQueueDrained(clientA.get());
    waitUntilSocketQueueDrained(clientB.get());

    ASSERT_TRUE(readyInTime(
        std::async(std::launch::async, [&scope]() { stdexec::sync_wait(scope.join()); })));
    EXPECT_EQ(0u, scope.pendingTaskCount());
    EXPECT_EQ(clientA->getAioThread(), probeA.stoppedOnThread.load());
    EXPECT_EQ(clientB->getAioThread(), probeB.stoppedOnThread.load());
}

// Closes the scope on the AIO thread of its pending read: onStop runs inline there, so the read
// completes stopped, and the task unwinds, before close() returns.
TEST(AsyncSocketOps, close_on_the_socket_aio_thread_with_a_pending_read)
{
    auto [client, accepted] = makeConnectedTcpPair();
    nx::Buffer buffer;
    buffer.reserve(64);
    CancelProbe probe;

    nx::coro::TaskScope scope;
    scope.spawn(readUntilStopped(client.get(), &buffer, &probe));
    waitUntilSocketQueueDrained(client.get());

    std::promise<size_t> closed;
    client->getAioThread()->post(nullptr,
        [&scope, &closed]()
        {
            scope.close();
            closed.set_value(scope.pendingTaskCount());
        });

    auto pendingAfterClose = closed.get_future();
    ASSERT_TRUE(readyInTime(pendingAfterClose));
    EXPECT_EQ(0u, pendingAfterClose.get());
    EXPECT_EQ(client->getAioThread(), probe.stoppedOnThread.load());
}

TEST(AsyncSocketOps, cancelled_timer_completes_from_its_aio_thread)
{
    CancelProbe probe;

    nx::coro::TaskScope scope;
    scope.spawn(sleepUntilStopped(&probe));

    ASSERT_TRUE(readyInTime(
        std::async(std::launch::async, [&scope]() { stdexec::sync_wait(scope.join()); })));
    EXPECT_TRUE(probe.stoppedOnThread.load() != nullptr);
}

TEST(AsyncSocketOps, completion_racing_a_stop_request_delivers_exactly_one_signal)
{
    for (int i = 0; i < 50; ++i)
    {
        auto [client, accepted] = makeConnectedTcpPair();
        NX_CRITICAL(client->setNonBlockingMode(false));

        nx::Buffer buffer;
        buffer.reserve(64);
        CancelProbe probe;

        nx::coro::TaskScope scope;
        scope.spawn(readUntilStopped(accepted.get(), &buffer, &probe));

        // Alternate which signal is likely to win the race.
        const nx::Buffer data("x");
        if (i % 2 == 0)
        {
            EXPECT_EQ(1, client->send(data));
            scope.requestStop();
        }
        else
        {
            scope.requestStop();
            EXPECT_EQ(1, client->send(data));
        }

        ASSERT_TRUE(readyInTime(probe.completed.get_future()));
        EXPECT_NE(probe.valueDelivered.load(), probe.stoppedOnThread.load() != nullptr);
        stdexec::sync_wait(scope.join());

        // A value completion resumes the task from inside the socket's completion handler,
        // whose epilogue is still running on the AIO thread for a moment after the task (and
        // scope) complete. Destroying the socket from this thread right away would race with
        // it; a queue barrier serializes.
        waitUntilSocketQueueDrained(accepted.get());
    }
}

// The completion handler is running on the timer's AIO thread when another thread requests
// stop, and onStop cancels synchronously. With the timer as the executor, onStop is queued
// to the AIO thread, so request_stop() returns without waiting for the handler.
TEST(AsyncSocketOps, stop_request_does_not_wait_for_a_completion_in_progress)
{
    Timer timer;
    std::atomic<bool> handlerEntered = false;
    std::atomic<bool> stopReturned = false;
    std::atomic<bool> handlerTimedOut = false;

    nx::coro::TaskScope scope;
    auto generation = std::make_shared<nx::coro::StopSource>();
    scope.spawn(
        [](Timer* timer,
            std::atomic<bool>* handlerEntered,
            std::atomic<bool>* stopReturned,
            std::atomic<bool>* handlerTimedOut) -> nx::coro::Task<>
        {
            co_await nx::coro::makeCallbackSender<>(
                timer,
                [=](auto completer)
                {
                    timer->start(1ms,
                        [=]()
                        {
                            *handlerEntered = true;
                            if (!waitFor(*stopReturned, 5s))
                            {
                                // A stop path is waiting for this handler: returning lets it
                                // finish, so the test fails instead of hanging.
                                *handlerTimedOut = true;
                                return;
                            }
                            completer();
                        });
                },
                [timer](const auto& completer) noexcept
                {
                    timer->cancelSync();
                    completer.setStopped();
                });
        }(&timer, &handlerEntered, &stopReturned, &handlerTimedOut),
        generation);

    ASSERT_TRUE(waitFor(handlerEntered, 5s));
    generation->request_stop();
    stopReturned = true;
    stdexec::sync_wait(scope.join());

    EXPECT_FALSE(handlerTimedOut.load());
    timer.pleaseStopSync();
}

} // namespace nx::network::aio::async::test
