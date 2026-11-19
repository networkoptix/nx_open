// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "ssl_stream_server_socket.h"

#include <nx/utils/scope_guard.h>

#include "encryption_detecting_stream_socket.h"
#include "ssl_stream_socket.h"

namespace nx::network::ssl {

namespace detail {

template<typename Delegate>
class AcceptedSslStreamSocketWrapper:
    public AbstractAcceptedSslStreamSocketWrapper
{
    using base_type = AbstractAcceptedSslStreamSocketWrapper;

public:
    AcceptedSslStreamSocketWrapper(
        std::unique_ptr<Delegate> delegate)
        :
        base_type(delegate.get()),
        m_delegate(std::move(delegate))
    {
    }

    virtual bool isEncryptionEnabled() const override
    {
        return m_delegate->isEncryptionEnabled();
    }

    virtual void handshakeAsync(
        nx::MoveOnlyFunc<void(SystemError::ErrorCode)> handler) override
    {
        m_delegate->handshakeAsync(std::move(handler));
    }

    virtual std::string serverName() const override
    {
        return m_delegate->serverName();
    }

private:
    std::unique_ptr<Delegate> m_delegate;
};

template<typename SslSocket>
std::unique_ptr<AcceptedSslStreamSocketWrapper<SslSocket>> makeAcceptedSslStreamSocketWrapper(
    Context* context,
    std::unique_ptr<AbstractStreamSocket> delegate)
{
    return std::make_unique<AcceptedSslStreamSocketWrapper<SslSocket>>(
        std::make_unique<SslSocket>(context, std::move(delegate)));
}

} // namespace detail

//-------------------------------------------------------------------------------------------------

StreamServerSocket::StreamServerSocket(
    Context* context,
    std::unique_ptr<AbstractStreamServerSocket> delegate,
    EncryptionUse encryptionUse)
    :
    base_type(delegate.get()),
    m_context(context),
    m_acceptor(
        std::move(delegate),
        [this](auto&&... args) { return createSocketWrapper(std::move(args)...); }),
    m_encryptionUse(encryptionUse)
{
    bindToAioThread(m_acceptor.getAioThread());
}

StreamServerSocket::~StreamServerSocket()
{
    m_acceptor.pleaseStopSync();
}

void StreamServerSocket::pleaseStop(
    nx::MoveOnlyFunc<void()> completionHandler)
{
    post(
        [this, completionHandler = std::move(completionHandler)]()
        {
            stopWhileInAioThread();
            completionHandler();
        });
}

void StreamServerSocket::pleaseStopSync()
{
    if (isInSelfAioThread())
    {
        stopWhileInAioThread();
    }
    else
    {
        std::promise<void> stopped;
        pleaseStop(
            [&stopped]()
            {
                stopped.set_value();
            });
        stopped.get_future().wait();
    }
}

void StreamServerSocket::bindToAioThread(
    nx::network::aio::AbstractAioThread* aioThread)
{
    base_type::bindToAioThread(aioThread);
    m_acceptor.bindToAioThread(aioThread);
    m_timer.bindToAioThread(aioThread);
}

bool StreamServerSocket::setNonBlockingMode(bool value)
{
    m_nonBlockingModeEnabled = value;
    return true;
}

bool StreamServerSocket::getNonBlockingMode(bool* value) const
{
    *value = m_nonBlockingModeEnabled;
    return true;
}

bool StreamServerSocket::listen(int backlog)
{
    // Always switching underlying socket to non-blocking mode as required by m_acceptor.
    if (!base_type::setNonBlockingMode(true) ||
        !base_type::listen(backlog))
    {
        return false;
    }

    m_acceptor.setReadyConnectionQueueSize(backlog);
    m_acceptor.start();
    return true;
}

void StreamServerSocket::acceptAsync(AcceptCompletionHandler handler)
{
    if (!m_nonBlockingModeEnabled)
    {
        return dispatch([this, handler = std::move(handler)]() mutable
            { postAcceptFailure(std::move(handler), SystemError::notSupported); });
    }

    acceptAsyncInternal(std::move(handler));
}

std::unique_ptr<AbstractStreamSocket> StreamServerSocket::accept()
{
    auto connection = m_nonBlockingModeEnabled
        ? acceptNonBlocking()
        : acceptBlocking();

    if (!connection || !connection->setNonBlockingMode(false))
        return nullptr;

    return connection;
}

void StreamServerSocket::cancelIoInAioThread()
{
    // Not base_type::cancelIoInAioThread(): it would cancel the accept that m_acceptor restarts
    // only on completion, and nothing would be accepted anymore.
    m_acceptor.cancelIOSync();
    m_timer.cancelSync();
    m_userHandler = nullptr;
    m_failedAccepts.clear();
}

std::unique_ptr<detail::AbstractAcceptedSslStreamSocketWrapper>
    StreamServerSocket::createSocketWrapper(
        std::unique_ptr<AbstractStreamSocket> delegate)
{
    switch (m_encryptionUse)
    {
        case EncryptionUse::always:
            return detail::makeAcceptedSslStreamSocketWrapper<ServerSideStreamSocket>(
                m_context,
                std::move(delegate));

        case EncryptionUse::autoDetectByReceivedData:
            return detail::makeAcceptedSslStreamSocketWrapper<EncryptionDetectingStreamSocket>(
                m_context,
                std::move(delegate));

        default:
            NX_ASSERT(false);
            return nullptr;
    }
}

std::unique_ptr<AbstractStreamSocket> StreamServerSocket::acceptNonBlocking()
{
    auto connection = m_acceptor.getNextConnectionIfAny();
    if (!connection)
        SystemError::setLastErrorCode(SystemError::wouldBlock);

    return connection;
}

std::unique_ptr<AbstractStreamSocket> StreamServerSocket::acceptBlocking()
{
    std::promise<std::tuple<
        SystemError::ErrorCode,
        std::unique_ptr<AbstractStreamSocket>>
        > accepted;

    // A cancel or a stop destroys the handler uncalled: the accept then ends as interrupted.
    acceptAsyncInternal(
        [&accepted,
            interrupted = nx::utils::makeScopeGuard([&accepted]()
                { accepted.set_value(std::make_tuple(SystemError::interrupted, nullptr)); })](
            SystemError::ErrorCode systemErrorCode,
            std::unique_ptr<AbstractStreamSocket> connection) mutable
        {
            interrupted.disarm();
            accepted.set_value(std::make_tuple(systemErrorCode, std::move(connection)));
        });

    auto result = accepted.get_future().get();
    auto connection = std::move(std::get<1>(result));
    if (!connection)
    {
        SystemError::setLastErrorCode(std::get<0>(result));
        return nullptr;
    }

    if (!connection->setNonBlockingMode(false))
        return nullptr;

    return connection;
}

void StreamServerSocket::acceptAsyncInternal(AcceptCompletionHandler handler)
{
    dispatch(
        [this, handler = std::move(handler)]() mutable
        {
            unsigned int timeout = 0;
            if (!getRecvTimeout(&timeout))
                return postAcceptFailure(std::move(handler), SystemError::getLastOSErrorCode());

            m_userHandler = std::move(handler);

            if (timeout > 0)
                startTimer(std::chrono::milliseconds(timeout));
            else
                m_timer.cancelSync();

            m_acceptor.acceptAsync(
                [this](auto&&... args) { onAccepted(std::move(args)...); });
        });
}

void StreamServerSocket::postAcceptFailure(
    AcceptCompletionHandler handler, SystemError::ErrorCode errorCode)
{
    // Kept apart from m_userHandler, which may belong to an accept in progress.
    const uint64_t id = ++m_lastFailedAcceptId;
    m_failedAccepts.emplace(id, std::move(handler));
    post(
        [this, id, errorCode]()
        {
            if (auto failed = m_failedAccepts.extract(id))
                failed.mapped()(errorCode, nullptr);
        });
}

void StreamServerSocket::startTimer(std::chrono::milliseconds timeout)
{
    m_timer.start(
        timeout,
        [this]()
        {
            m_acceptor.cancelIOSync();
            nx::swapAndCall(m_userHandler, SystemError::timedOut, nullptr);
        });
}

void StreamServerSocket::onAccepted(
    SystemError::ErrorCode systemErrorCode,
    std::unique_ptr<AbstractStreamSocket> connection)
{
    m_timer.cancelSync();
    nx::swapAndCall(m_userHandler, systemErrorCode, std::move(connection));
}

void StreamServerSocket::stopWhileInAioThread()
{
    m_acceptor.pleaseStopSync();
    m_timer.pleaseStopSync();
    m_userHandler = nullptr;
    m_failedAccepts.clear();
}

} // namespace nx::network::ssl
