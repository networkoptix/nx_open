// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include "socket_delegate.h"

namespace nx::network {

/**
 * Socket that delegates reads and writes to different sockets. Socket options not overridden here
 * apply only to the receive channel of a client and to the send channel of a server.
 */
class NX_NETWORK_API SeparateUpDownChannelDelegate: public StreamSocketDelegate
{
    using base_type = StreamSocketDelegate;

public:
    enum class Purpose
    {
        client,
        server,
    };

    SeparateUpDownChannelDelegate(std::unique_ptr<AbstractStreamSocket> receiveChannel,
        std::unique_ptr<AbstractStreamSocket> sendChannel,
        Purpose purpose);

    virtual void bindToAioThread(aio::AbstractAioThread* aioThread) override;

    virtual bool setNonBlockingMode(bool val) override;

    virtual void readSomeAsync(nx::Buffer* const buffer, IoCompletionHandler handler) override;

    virtual void sendAsync(const nx::Buffer* buffer, IoCompletionHandler handler) override;

    virtual int recv(void* buffer, std::size_t bufferLen, int flags) override;
    virtual int send(const void* buffer, std::size_t bufferLen) override;

    /** Both channels, to interrupt a blocking call on either. */
    virtual bool close() override;
    virtual bool shutdown() override;

    virtual bool setRecvTimeout(unsigned int ms) override;
    virtual bool getRecvTimeout(unsigned int* millis) const override;
    virtual bool setSendTimeout(unsigned int ms) override;
    virtual bool getSendTimeout(unsigned int* millis) const override;

protected:
    virtual void cancelIoInAioThread(nx::network::aio::EventType eventType) override;

private:
    std::unique_ptr<AbstractStreamSocket> m_receiveChannel;
    std::unique_ptr<AbstractStreamSocket> m_sendChannel;
};

} // namespace nx::network
