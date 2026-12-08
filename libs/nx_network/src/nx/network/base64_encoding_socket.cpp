// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "base64_encoding_socket.h"

#include <nx/utils/base64.h>

namespace nx::network {

Base64EncodingSocket::Base64EncodingSocket(std::unique_ptr<AbstractStreamSocket> socket):
    base_type(socket.get()),
    m_socket(std::move(socket))
{
}

int Base64EncodingSocket::send(const void* buffer, std::size_t bufferLen)
{
    if (bufferLen == 0)
        return 0;

    const std::string encoded =
        nx::utils::toBase64(std::string_view(static_cast<const char*>(buffer), bufferLen));

    // A partial send of the encoding has no size in the given data.
    for (std::size_t sent = 0; sent < encoded.size();)
    {
        const int result = m_socket->send(encoded.data() + sent, encoded.size() - sent);
        if (result <= 0)
            return result;
        sent += (std::size_t) result;
    }
    return (int) bufferLen;
}

void Base64EncodingSocket::sendAsync(const nx::Buffer* buffer, IoCompletionHandler handler)
{
    m_encodedSendBuffer =
        nx::Buffer(nx::utils::toBase64(std::string_view(buffer->data(), buffer->size())));
    m_socket->sendAsync(&m_encodedSendBuffer,
        [bufferSize = buffer->size(), handler = std::move(handler)](
            SystemError::ErrorCode errorCode, std::size_t /*bytesSent*/) mutable
        { handler(errorCode, errorCode == SystemError::noError ? bufferSize : 0); });
}

} // namespace nx::network
