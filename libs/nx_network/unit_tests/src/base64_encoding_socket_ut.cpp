// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/network/base64_encoding_socket.h>
#include <nx/network/system_socket.h>
#include <nx/utils/base64.h>
#include <nx/utils/test_support/sync_queue.h>

namespace nx::network::test {

class Base64EncodingSocket: public ::testing::Test
{
protected:
    std::unique_ptr<network::Base64EncodingSocket> socket;
    std::unique_ptr<AbstractStreamSocket> accepted;

    void SetUp() override
    {
        TCPServerSocket server(AF_INET);
        ASSERT_TRUE(server.bind(SocketAddress(HostAddress::localhost, 0)));
        ASSERT_TRUE(server.listen());

        auto client = std::make_unique<TCPSocket>(AF_INET);
        ASSERT_TRUE(client->connect(server.getLocalAddress(), kNoTimeout));
        socket = std::make_unique<network::Base64EncodingSocket>(std::move(client));

        accepted = server.accept();
        ASSERT_TRUE(accepted);
        ASSERT_TRUE(accepted->setRecvTimeout(std::chrono::seconds(5)));
    }

    void TearDown() override
    {
        if (socket)
            socket->pleaseStopSync();
    }

    std::string receive(std::size_t size)
    {
        std::string data(size, '\0');
        const int bytesRead = accepted->recv(data.data(), data.size(), MSG_WAITALL);
        data.resize(bytesRead > 0 ? (std::size_t) bytesRead : 0);
        return data;
    }
};

TEST_F(Base64EncodingSocket, eachSendIsEncodedEntirely)
{
    for (const std::string message: {"a", "ab", "abc", "abcd", "abcde"})
    {
        ASSERT_EQ((int) message.size(), socket->send(message.data(), message.size()));
        const auto expected = nx::utils::toBase64(message);
        ASSERT_EQ(expected, receive(expected.size()));
    }
}

TEST_F(Base64EncodingSocket, sendAsyncReportsSizeOfGivenData)
{
    ASSERT_TRUE(socket->setNonBlockingMode(true));
    const nx::Buffer message("hello");
    nx::utils::TestSyncQueue<std::pair<SystemError::ErrorCode, std::size_t>> results;
    socket->sendAsync(&message,
        [&results](SystemError::ErrorCode errorCode, std::size_t bytesSent)
        { results.push({errorCode, bytesSent}); });

    const auto result = results.pop();
    ASSERT_EQ(SystemError::noError, result.first);
    ASSERT_EQ(message.size(), result.second);
    const auto expected = nx::utils::toBase64(std::string_view("hello"));
    ASSERT_EQ(expected, receive(expected.size()));
}

} // namespace nx::network::test
