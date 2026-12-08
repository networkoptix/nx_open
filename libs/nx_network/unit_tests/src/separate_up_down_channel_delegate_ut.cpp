// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <future>

#include <gtest/gtest.h>

#include <nx/network/separate_up_down_channel_delegate.h>
#include <nx/network/system_socket.h>

namespace nx::network::test {

using namespace std::chrono_literals;

class SeparateUpDownChannelDelegate: public ::testing::Test
{
protected:
    std::unique_ptr<network::SeparateUpDownChannelDelegate> socket;
    AbstractStreamSocket* receiveChannel = nullptr;
    AbstractStreamSocket* sendChannel = nullptr;
    std::unique_ptr<AbstractStreamSocket> receivePeer;
    std::unique_ptr<AbstractStreamSocket> sendPeer;

    void SetUp() override
    {
        TCPServerSocket server(AF_INET);
        ASSERT_TRUE(server.bind(SocketAddress(HostAddress::localhost, 0)));
        ASSERT_TRUE(server.listen());

        auto receive = connect(server, &receivePeer);
        auto send = connect(server, &sendPeer);
        ASSERT_TRUE(receive && send);
        receiveChannel = receive.get();
        sendChannel = send.get();

        socket = std::make_unique<network::SeparateUpDownChannelDelegate>(std::move(receive),
            std::move(send),
            network::SeparateUpDownChannelDelegate::Purpose::client);
    }

    void TearDown() override
    {
        if (socket)
            socket->pleaseStopSync();
    }

    static std::unique_ptr<AbstractStreamSocket> connect(
        TCPServerSocket& server, std::unique_ptr<AbstractStreamSocket>* accepted)
    {
        auto client = std::make_unique<TCPSocket>(AF_INET);
        if (!client->connect(server.getLocalAddress(), kNoTimeout))
            return nullptr;
        *accepted = server.accept();
        return *accepted ? std::move(client) : nullptr;
    }

    static unsigned int recvTimeout(const AbstractStreamSocket* s)
    {
        unsigned int value = 0;
        EXPECT_TRUE(s->getRecvTimeout(&value));
        return value;
    }

    static unsigned int sendTimeout(const AbstractStreamSocket* s)
    {
        unsigned int value = 0;
        EXPECT_TRUE(s->getSendTimeout(&value));
        return value;
    }
};

TEST_F(SeparateUpDownChannelDelegate, eachTimeoutIsSetOnItsChannel)
{
    const unsigned int sendChannelRecvTimeout = recvTimeout(sendChannel);
    const unsigned int receiveChannelSendTimeout = sendTimeout(receiveChannel);

    ASSERT_TRUE(socket->setRecvTimeout(1234));
    ASSERT_TRUE(socket->setSendTimeout(4321));

    ASSERT_EQ(1234u, recvTimeout(socket.get()));
    ASSERT_EQ(1234u, recvTimeout(receiveChannel));
    ASSERT_EQ(sendChannelRecvTimeout, recvTimeout(sendChannel));

    ASSERT_EQ(4321u, sendTimeout(socket.get()));
    ASSERT_EQ(4321u, sendTimeout(sendChannel));
    ASSERT_EQ(receiveChannelSendTimeout, sendTimeout(receiveChannel));
}

TEST_F(SeparateUpDownChannelDelegate, shutdownInterruptsBlockingRecv)
{
    ASSERT_TRUE(socket->setRecvTimeout(0)); //< No timeout: only the shutdown ends the recv.
    auto recvResult = std::async(std::launch::async,
        [this]()
        {
            char data[1];
            return socket->recv(data, sizeof(data), 0);
        });
    socket->shutdown();
    ASSERT_EQ(std::future_status::ready, recvResult.wait_for(5s));
    ASSERT_LE(recvResult.get(), 0);
}

TEST_F(SeparateUpDownChannelDelegate, shutdownAppliesToBothChannels)
{
    socket->shutdown();

    for (const auto& peer: {receivePeer.get(), sendPeer.get()})
    {
        ASSERT_TRUE(peer->setRecvTimeout(5000));
        char data[1];
        ASSERT_EQ(0, peer->recv(data, sizeof(data), 0));
    }
}

} // namespace nx::network::test
