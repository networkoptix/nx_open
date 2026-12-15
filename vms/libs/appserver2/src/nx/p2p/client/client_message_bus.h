// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <deque>
#include <memory>
#include <optional>

#include <QtCore/QMap>
#include <QtCore/QThread>
#include <QtCore/QTimer>

#include <nx/utils/elapsed_timer.h>
#include <nx/utils/thread/mutex.h>
#include <nx/vms/api/data/peer_data.h>
#include <nx/vms/api/data/runtime_data.h>
#include <transaction/abstract_transaction_message_bus.h>
#include <transaction/connection_guard_shared_state.h>

#include "client_bus_transport.h"

namespace nx::p2p::client {

/**
 * The transaction bus as a client sees it: one connection to the Server it is logged in to,
 * which sends the Site's transactions and receives nothing but credential updates.
 *
 * It speaks the same protocol as nx::p2p::MessageBus does with a client peer - the handshake
 * headers, one transaction per message, the reconnect limits and the signals - and leaves out
 * everything a client never uses: routing, subscriptions, peers other than the Server.
 * The connection itself is a ClientBusTransport, so it can be carried by whatever a platform
 * offers.
 */
class ClientMessageBus: public ec2::AbstractTransactionMessageBus
{
    Q_OBJECT
    using base_type = ec2::AbstractTransactionMessageBus;

public:
    ClientMessageBus(nx::vms::common::SystemContext* systemContext,
        nx::vms::api::PeerType peerType,
        ec2::QnJsonTransactionSerializer* jsonTranSerializer,
        ec2::QnUbjsonTransactionSerializer* ubjsonTranSerializer);
    virtual ~ClientMessageBus() override;

    /**
     * Replaces the transport every bus makes from its next connection on; an empty factory
     * restores the default. For tests.
     */
    static void setTransportFactory(ClientBusTransportFactory factory);

    virtual void start() override;
    virtual void stop() override;

    /** The runtime info of other peers received over the current connection. */
    QMap<nx::vms::api::PersistentIdData, nx::vms::api::RuntimeData> runtimeInfo() const;

    virtual QSet<nx::Uuid> directlyConnectedClientPeers() const override;
    virtual QSet<nx::Uuid> directlyConnectedServerPeers() const override;

    virtual nx::Uuid routeToPeerVia(const nx::Uuid& dstPeer,
        int* distance,
        nx::network::SocketAddress* knownPeerAddress) const override;
    virtual int distanceToPeer(const nx::Uuid& dstPeer) const override;

    virtual void addOutgoingConnectionToPeer(const nx::Uuid& id,
        nx::vms::api::PeerType peerType,
        const nx::Url& url,
        std::optional<nx::network::http::Credentials> credentials = std::nullopt,
        nx::network::ssl::AdapterFunc adapterFunc = nx::network::ssl::kDefaultCertificateCheck)
        override;
    virtual void removeOutgoingConnectionFromPeer(const nx::Uuid& id) override;
    virtual void updateOutgoingConnection(
        const nx::Uuid& id, nx::network::http::Credentials credentials) override;

    virtual void dropConnections() override;

    virtual ec2::ConnectionInfos connectionInfos() const override;

    virtual void setHandler(ec2::ECConnectionNotificationManager* handler) override;
    virtual void removeHandler(ec2::ECConnectionNotificationManager* handler) override;

    virtual ec2::QnJsonTransactionSerializer* jsonTranSerializer() const override;
    virtual ec2::QnUbjsonTransactionSerializer* ubjsonTranSerializer() const override;

    virtual ec2::ConnectionGuardSharedState* connectionGuardSharedState() override;

private:
    enum class Outcome
    {
        closed,
        error,
        handshakeError,
        unauthorized,
        forbidden,
    };

    struct Remote
    {
        nx::Uuid id;
        nx::Url url;
        std::optional<nx::network::http::Credentials> credentials;
        nx::network::ssl::AdapterFunc adapterFunc;
        std::deque<nx::utils::ElapsedTimer> recentFailures;
        std::optional<Outcome> lastOutcome;
    };

    nx::vms::api::PeerData localPeer() const;
    nx::vms::api::PeerDataEx localPeerEx() const;

    void doPeriodicTasks();
    void connectToRemote();
    void onOpened(ClientBusTransport::Failure failure, ClientBusTransport::Response response);
    void onMessage(const nx::Buffer& message);
    void closeConnection(Outcome outcome, const QString& reason);
    void sendCredentials();

    template<typename Transaction>
    void gotTransaction(const Transaction& transaction);

private:
    ec2::QnJsonTransactionSerializer* const m_jsonTranSerializer;
    ec2::QnUbjsonTransactionSerializer* const m_ubjsonTranSerializer;
    ec2::ConnectionGuardSharedState m_connectionGuardSharedState;

    std::unique_ptr<QThread> m_thread;
    QTimer* m_timer = nullptr;

    mutable nx::Mutex m_mutex;
    ec2::ECConnectionNotificationManager* m_handler = nullptr;
    bool m_started = false;
    std::optional<Remote> m_remote;
    std::optional<nx::vms::api::PeerDataEx> m_connectedPeer;
    QMap<nx::vms::api::PersistentIdData, nx::vms::api::RuntimeData> m_lastRuntimeInfo;

    // Owned by the bus thread.
    std::unique_ptr<ClientBusTransport> m_transport;
    std::optional<nx::network::http::Credentials> m_serverCredentials;
    nx::utils::ElapsedTimer m_sinceLastAttempt;
};

} // namespace nx::p2p::client
