// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <cstddef>
#include <memory>
#include <utility>

#include <nx/network/abstract_socket.h>
#include <nx/network/aio/aio_thread.h>
#include <nx/network/aio/timer.h>
#include <nx/utils/coro/task.h>

/**
 * Socket and timer operations as senders, after P2762. They complete on the socket's AIO thread,
 * unless stop was requested before they started. On stop, the I/O is cancelled before the
 * operation completes with set_stopped, so a coroutine may own its socket without pleaseStop():
 * <pre><code>
 * nx::coro::Task<void> serve(std::unique_ptr<AbstractStreamSocket> socket)
 * {
 *     nx::Buffer buffer;
 *     buffer.reserve(kBufferSize);
 *     while (true)
 *     {
 *         auto [errorCode, bytesRead] = co_await async::readSome(socket.get(), &buffer);
 *         if (errorCode != SystemError::noError || bytesRead == 0)
 *             break;
 *         co_await async::send(socket.get(), &buffer);
 *         buffer.clear();
 *     }
 * }
 * </code></pre>
 *
 * A stop requested on another thread completes later, on the socket's AIO thread, so that thread
 * must not be blocked waiting for it.
 * After set_value, the completion handler is still running: destroy the socket on its AIO thread.
 * A coroutine owning several sockets binds them to one AIO thread, where it then ends.
 */
namespace nx::network::aio::async {

namespace detail {

// The object is the executor, so cancel() runs on its AIO thread, where it guarantees that the
// handler is never called afterwards.
template<typename... Values, typename Object, typename Initiate, typename Cancel>
[[nodiscard]] auto aioOperation(Object* object, Initiate initiate, Cancel cancel)
{
    return nx::coro::makeCallbackSender<Values...>(object,
        std::move(initiate),
        [cancel = std::move(cancel)](const auto& completer) noexcept
        {
            cancel();
            completer.setStopped();
        });
}

} // namespace detail

/** set_value(errorCode, bytesRead), as readSomeAsync(); socket and buffer must outlive it. */
[[nodiscard]] inline auto readSome(AbstractCommunicatingSocket* socket, nx::Buffer* buffer)
{
    return detail::aioOperation<SystemError::ErrorCode, std::size_t>(
        socket,
        [socket, buffer](auto completer) { socket->readSomeAsync(buffer, std::move(completer)); },
        [socket]() { socket->cancelIOSync(aio::EventType::etRead); });
}

/** set_value(errorCode, bytesSent), as sendAsync(); socket and buffer must outlive it. */
[[nodiscard]] inline auto send(AbstractCommunicatingSocket* socket, const nx::Buffer* buffer)
{
    return detail::aioOperation<SystemError::ErrorCode, std::size_t>(
        socket,
        [socket, buffer](auto completer) { socket->sendAsync(buffer, std::move(completer)); },
        [socket]() { socket->cancelIOSync(aio::EventType::etWrite); });
}

/** Uses the socket's send timeout. */
[[nodiscard]] inline auto connect(AbstractCommunicatingSocket* socket, SocketAddress address)
{
    return detail::aioOperation<SystemError::ErrorCode>(
        socket,
        [socket, address = std::move(address)](auto completer)
        { socket->connectAsync(address, std::move(completer)); },
        // A connect is a write event.
        [socket]() { socket->cancelIOSync(aio::EventType::etWrite); });
}

/** The accepted socket may be bound to any AIO thread. */
[[nodiscard]] inline auto accept(AbstractStreamServerSocket* serverSocket)
{
    return detail::aioOperation<SystemError::ErrorCode, std::unique_ptr<AbstractStreamSocket>>(
        serverSocket,
        [serverSocket](auto completer) { serverSocket->acceptAsync(std::move(completer)); },
        [serverSocket]() { serverSocket->cancelIOSync(); });
}

/** P2762's async_resume_after. The timer must not be waiting: Timer::start() replaces a wait. */
[[nodiscard]] inline auto resumeAfter(Timer* timer, std::chrono::milliseconds delay)
{
    return detail::aioOperation<>(
        timer,
        [timer, delay](auto completer) { timer->start(delay, std::move(completer)); },
        [timer]() { timer->cancelSync(); });
}

} // namespace nx::network::aio::async
