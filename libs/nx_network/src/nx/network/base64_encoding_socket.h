// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <memory>

#include "socket_delegate.h"

namespace nx::network {

/**
 * Sends each buffer as a complete padded base64 block; receives as is. Sends report the size of
 * the given data, not of its encoding.
 */
class NX_NETWORK_API Base64EncodingSocket: public StreamSocketDelegate
{
    using base_type = StreamSocketDelegate;

public:
    explicit Base64EncodingSocket(std::unique_ptr<AbstractStreamSocket> socket);

    virtual int send(const void* buffer, std::size_t bufferLen) override;
    virtual void sendAsync(const nx::Buffer* buffer, IoCompletionHandler handler) override;

private:
    std::unique_ptr<AbstractStreamSocket> m_socket;
    nx::Buffer m_encodedSendBuffer;
};

} // namespace nx::network
