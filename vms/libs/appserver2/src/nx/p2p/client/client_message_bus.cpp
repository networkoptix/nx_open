// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "client_message_bus.h"

#include <QtCore/QJsonObject>
#include <QtCore/QUrlQuery>

#include <api/runtime_info_manager.h>
#include <nx/network/cloud/cloud_connect_controller.h>
#include <nx/network/http/custom_headers.h>
#include <nx/network/rest/auth_result.h>
#include <nx/network/socket_global.h>
#include <nx/p2p/p2p_connection_base.h>
#include <nx/p2p/p2p_serialization.h>
#include <nx/reflect/string_conversion.h>
#include <nx/utils/log/log.h>
#include <nx/vms/api/data/update_credentials_data.h>
#include <nx/vms/api/data/update_sequence_data.h>
#include <nx/vms/api/protocol_version.h>
#include <nx/vms/common/system_settings.h>
#include <nx/vms/ec2/ec_connection_notification_manager.h>
#include <transaction/json_transaction_serializer.h>
#include <transaction/transaction_message_bus_priv.h>
#include <transaction/ubjson_transaction_serializer.h>

#include "nx_network_client_bus_transport.h"

namespace nx::p2p::client {

using namespace std::chrono;
using namespace nx::vms::api;

namespace {

constexpr milliseconds kTimerInterval = 500ms;

// The limits nx::p2p::MessageBus applies to an outgoing connection.
constexpr milliseconds kMinAttemptInterval = 1s;
constexpr milliseconds kFailureMemory = 10s;
constexpr int kMaxRecentFailures = 2;

// The first Server protocol version that accepts a credentials update over the bus.
constexpr int kMinProtoVersionForCredentialsUpdate = 6100;

ClientBusTransportFactory& transportFactory()
{
    static ClientBusTransportFactory factory;
    return factory;
}

} // namespace

ClientMessageBus::ClientMessageBus(nx::vms::common::SystemContext* systemContext,
    PeerType /*peerType*/,
    ec2::QnJsonTransactionSerializer* jsonTranSerializer,
    ec2::QnUbjsonTransactionSerializer* ubjsonTranSerializer):
    base_type(systemContext),
    m_jsonTranSerializer(jsonTranSerializer),
    m_ubjsonTranSerializer(ubjsonTranSerializer),
    m_thread(std::make_unique<QThread>())
{
    // Deserializing a large Site's full info takes long enough to be kept off the caller's
    // thread, which is usually the GUI one.
    m_thread->setObjectName("ClientMessageBus");
    moveToThread(m_thread.get());

    connect(m_thread.get(),
        &QThread::started,
        this,
        [this]()
        {
            m_timer = new QTimer(this);
            connect(m_timer, &QTimer::timeout, this, &ClientMessageBus::doPeriodicTasks);
            m_timer->start(kTimerInterval);
        });
    connect(
        m_thread.get(),
        &QThread::finished,
        this,
        [this]()
        {
            delete m_timer;
            m_timer = nullptr;
            m_transport.reset();
        },
        Qt::DirectConnection);
}

ClientMessageBus::~ClientMessageBus()
{
    stop();
}

void ClientMessageBus::setTransportFactory(ClientBusTransportFactory factory)
{
    transportFactory() = std::move(factory);
}

PeerData ClientMessageBus::localPeer() const
{
    return runtimeInfoManager()->localInfo().data.peer;
}

PeerDataEx ClientMessageBus::localPeerEx() const
{
    PeerDataEx result;
    result.assign(localPeer());
    result.systemId = globalSettings()->localSystemId();
    result.cloudHost = nx::network::SocketGlobals::cloud().cloudHost().c_str();
    result.aliveUpdateIntervalMs =
        duration_cast<milliseconds>(globalSettings()->aliveUpdateInterval()).count();
    result.protoVersion = protocolVersion();
    return result;
}

void ClientMessageBus::start()
{
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        m_started = true;
    }
    m_thread->start();
}

void ClientMessageBus::stop()
{
    // No peerLost: the session is being torn down, and a lost Server would read as a reason to
    // reconnect.
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        m_started = false;
        m_remote.reset();
        m_connectedPeer.reset();
    }

    if (m_thread->isRunning())
    {
        m_thread->exit();
        m_thread->wait();
    }
}

QMap<PersistentIdData, RuntimeData> ClientMessageBus::runtimeInfo() const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    return m_lastRuntimeInfo;
}

QSet<nx::Uuid> ClientMessageBus::directlyConnectedClientPeers() const
{
    return {};
}

QSet<nx::Uuid> ClientMessageBus::directlyConnectedServerPeers() const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    if (m_connectedPeer)
        return {m_connectedPeer->id};
    return {};
}

nx::Uuid ClientMessageBus::routeToPeerVia(
    const nx::Uuid& dstPeer, int* distance, nx::network::SocketAddress* /*knownPeerAddress*/) const
{
    *distance = distanceToPeer(dstPeer);
    return *distance == 1 ? dstPeer : nx::Uuid();
}

int ClientMessageBus::distanceToPeer(const nx::Uuid& dstPeer) const
{
    if (dstPeer == localPeer().id)
        return 0;

    NX_MUTEX_LOCKER lock(&m_mutex);
    if (m_connectedPeer && m_connectedPeer->id == dstPeer)
        return 1;
    return std::numeric_limits<int>::max();
}

void ClientMessageBus::addOutgoingConnectionToPeer(const nx::Uuid& id,
    PeerType peerType,
    const nx::Url& url,
    std::optional<nx::network::http::Credentials> credentials,
    nx::network::ssl::AdapterFunc adapterFunc)
{
    // Only the Server the client is logged in to; a cloud Server would need the /cdb path.
    NX_ASSERT(peerType == PeerType::server, "Unsupported peer type %1", peerType);

    Remote remote;
    remote.id = id;
    remote.url = url;
    // Follows MessageBus. The Server's answer decides the mode: on a Site with WebSocket turned
    // off it does not upgrade on either path.
    remote.url.setPath(globalSettings()->isWebSocketEnabled()
            ? ConnectionBase::kWebsocketUrlPath
            : ConnectionBase::kHttpHandshakeUrlPath);
    remote.credentials = std::move(credentials);
    remote.adapterFunc = std::move(adapterFunc);

    bool replaced = false;
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        replaced = m_remote && m_remote->id != id;
        m_remote = std::move(remote);
    }
    NX_VERBOSE(this, "Connecting to %1 at %2", id, url);
    if (replaced)
    {
        QMetaObject::invokeMethod(
            this,
            [this]() { closeConnection(Outcome::closed, "Connection replaced"); },
            Qt::QueuedConnection);
    }
    QMetaObject::invokeMethod(this, &ClientMessageBus::doPeriodicTasks, Qt::QueuedConnection);
}

void ClientMessageBus::removeOutgoingConnectionFromPeer(const nx::Uuid& id)
{
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        if (!m_remote || m_remote->id != id)
            return;
        m_remote.reset();
    }
    QMetaObject::invokeMethod(
        this,
        [this]() { closeConnection(Outcome::closed, "Connection removed"); },
        Qt::QueuedConnection);
}

void ClientMessageBus::updateOutgoingConnection(
    const nx::Uuid& id, nx::network::http::Credentials credentials)
{
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        if (!m_remote || m_remote->id != id)
        {
            NX_DEBUG(this, "Can not find connection '%1'", id);
            return;
        }
        m_remote->credentials = std::move(credentials);
    }
    QMetaObject::invokeMethod(this, &ClientMessageBus::sendCredentials, Qt::QueuedConnection);
}

void ClientMessageBus::dropConnections()
{
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        m_remote.reset();
    }
    QMetaObject::invokeMethod(
        this,
        [this]() { closeConnection(Outcome::closed, "Connections dropped"); },
        Qt::QueuedConnection);
}

ec2::ConnectionInfos ClientMessageBus::connectionInfos() const
{
    return {};
}

void ClientMessageBus::setHandler(ec2::ECConnectionNotificationManager* handler)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    NX_ASSERT(!m_handler);
    m_handler = handler;
}

void ClientMessageBus::removeHandler(ec2::ECConnectionNotificationManager* handler)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    if (NX_ASSERT(m_handler == handler))
        m_handler = nullptr;
}

ec2::QnJsonTransactionSerializer* ClientMessageBus::jsonTranSerializer() const
{
    return m_jsonTranSerializer;
}

ec2::QnUbjsonTransactionSerializer* ClientMessageBus::ubjsonTranSerializer() const
{
    return m_ubjsonTranSerializer;
}

ec2::ConnectionGuardSharedState* ClientMessageBus::connectionGuardSharedState()
{
    return &m_connectionGuardSharedState;
}

void ClientMessageBus::doPeriodicTasks()
{
    if (m_transport)
        return;

    if (m_sinceLastAttempt.isValid() && !m_sinceLastAttempt.hasExpired(kMinAttemptInterval))
        return;

    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        if (!m_started || !m_remote)
            return;

        auto& failures = m_remote->recentFailures;
        std::erase_if(
            failures, [](const auto& timer) { return timer.hasExpired(kFailureMemory); });
        if (std::ssize(failures) >= kMaxRecentFailures
            || (!failures.empty() && m_remote->lastOutcome == Outcome::unauthorized))
        {
            return;
        }
    }

    connectToRemote();
}

void ClientMessageBus::connectToRemote()
{
    const auto local = localPeerEx();

    ClientBusTransport::Request request;
    nx::network::ssl::AdapterFunc adapterFunc;
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        if (!m_remote)
            return;
        request.url = m_remote->url;
        request.credentials = m_remote->credentials;
        adapterFunc = m_remote->adapterFunc;
        m_lastRuntimeInfo.clear();
    }
    m_serverCredentials = request.credentials;

    QUrlQuery query(request.url.query());
    query.addQueryItem("format", nx::toString(local.dataFormat));
    const auto& localInfo = runtimeInfoManager()->localInfo();
    if (!localInfo.data.videoWallInstanceGuid.isNull())
    {
        query.addQueryItem(Qn::VIDEOWALL_INSTANCE_HEADER_NAME,
            localInfo.data.videoWallInstanceGuid.toSimpleString());
    }
    request.url.setQuery(query);

    serializePeerData(request.headers, local, local.dataFormat);
    request.headers.emplace(
        Qn::EC2_RUNTIME_GUID_HEADER_NAME, local.instanceId.toSimpleStdString());
    request.headers.emplace(
        Qn::EC2_CONNECTION_GUID_HEADER_NAME, nx::Uuid::createUuid().toSimpleStdString());
    request.headers.emplace(Qn::EC2_PING_ENABLED_HEADER_NAME, "true");
    request.textFrames = local.dataFormat == Qn::SerializationFormat::json;
    request.keepAliveTimeout = globalSettings()->aliveUpdateInterval();

    m_sinceLastAttempt.restart();

    const auto& factory = transportFactory();
    m_transport = factory
        ? factory(std::move(adapterFunc))
        : std::make_unique<NxNetworkClientBusTransport>(std::move(adapterFunc));
    m_transport->open(std::move(request),
        this,
        {
            .opened = [this](auto failure, auto response)
            { onOpened(failure, std::move(response)); },
            .message = [this](nx::Buffer message) { onMessage(message); },
            .closed = [this]() { closeConnection(Outcome::error, "Connection closed"); },
        });
}

void ClientMessageBus::onOpened(
    ClientBusTransport::Failure failure, ClientBusTransport::Response response)
{
    using Failure = ClientBusTransport::Failure;
    using namespace nx::network::http;

    nx::Uuid remoteId;
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        if (m_remote)
            remoteId = m_remote->id;
    }

    if (remoteId.isNull())
    {
        closeConnection(Outcome::closed, "Connection removed");
        return;
    }

    if (failure != Failure::none)
    {
        closeConnection(
            failure == Failure::tls ? Outcome::handshakeError : Outcome::error, "Request failed");
        return;
    }

    if (response.statusCode == StatusCode::unauthorized)
    {
        auto authResult = nx::network::rest::AuthResult::Auth_UnknownError;
        const auto value = getHeaderValue(response.headers, Qn::AUTH_RESULT_HEADER_NAME);
        if (!nx::reflect::fromString(value, &authResult))
            NX_DEBUG(this, "Unexpected `%1` value: `%2`", Qn::AUTH_RESULT_HEADER_NAME, value);

        closeConnection(Outcome::unauthorized, "Unauthorized");
        emit remotePeerUnauthorized(remoteId, authResult);
        return;
    }

    if (response.statusCode == StatusCode::forbidden)
    {
        closeConnection(Outcome::forbidden, "Forbidden");
        emit remotePeerForbidden(remoteId, QString::fromUtf8(response.body.toByteArray()));
        return;
    }

    const auto remotePeer = deserializePeerData(response.headers, localPeer().dataFormat);
    if (remotePeer.id.isNull() || remotePeer.id != remoteId)
    {
        closeConnection(Outcome::error,
            nx::format(
                "Remote peer id %1 does not match the expected %2", remotePeer.id, remoteId));
        return;
    }

    if (!response.connected)
    {
        closeConnection(Outcome::error, "The transport could not carry messages");
        return;
    }

    bool stillWanted = false;
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        stillWanted = m_remote && m_remote->id == remotePeer.id;
        if (stillWanted)
            m_connectedPeer = remotePeer;
    }
    if (!stillWanted) //< Removed or stopped while the answer was being read.
    {
        closeConnection(Outcome::closed, "Connection removed");
        return;
    }
    NX_DEBUG(this, "Connected to %1", remotePeer.id);
    sendCredentials(); //< In case they were updated during the handshake.
    emit peerFound(remotePeer.id, remotePeer.peerType);
}

void ClientMessageBus::onMessage(const nx::Buffer& message)
{
    const auto format = localPeer().dataFormat;
    const auto data = message.toByteArray();

    QJsonObject json;
    if (format == Qn::SerializationFormat::json && !QJson::deserialize(data, &json))
    {
        closeConnection(Outcome::error, "Bad transaction data");
        return;
    }

    const bool ok = ec2::handleTransaction(
        this,
        format,
        data,
        json["tran"],
        [this](const auto& transaction) { gotTransaction(transaction); },
        [](Qn::SerializationFormat, const ec2::QnAbstractTransaction&, const QByteArray&)
        { return false; });

    if (!ok)
        closeConnection(Outcome::error, "Bad transaction data");
}

template<typename Transaction>
void ClientMessageBus::gotTransaction(const Transaction& transaction)
{
    using Params = std::decay_t<decltype(transaction.params)>;

    if constexpr (std::is_same_v<Params, UpdateSequenceData>)
    {
        return; //< Routing information, meaningless to a client.
    }
    else
    {
        if constexpr (std::is_same_v<Params, RuntimeData>)
        {
            const PersistentIdData peerId(transaction.params.peer);
            if (peerId.id == localPeer().id)
                return; //< This client's own, as the Server last saw it.
            NX_MUTEX_LOCKER lock(&m_mutex);
            if (m_lastRuntimeInfo.value(peerId) == transaction.params)
                return; //< Already known.
            m_lastRuntimeInfo[peerId] = transaction.params;
        }
        else if constexpr (std::is_same_v<Params, IdData>)
        {
            // So that the peer's unchanged RuntimeData, sent again when it is back, is not
            // dropped as already known.
            if (transaction.command == ec2::ApiCommand::runtimeInfoRemoved)
            {
                const auto& id = transaction.params.id;
                NX_MUTEX_LOCKER lock(&m_mutex);
                erase_if(m_lastRuntimeInfo,
                    [&id](const auto& it)
                    { return it.key().id == id || it.value().parentServerId == id; });
            }
        }

        ec2::ECConnectionNotificationManager* handler = nullptr;
        {
            NX_MUTEX_LOCKER lock(&m_mutex);
            handler = m_handler;
        }
        if (handler)
            handler->triggerNotification(transaction, ec2::NotificationSource::Remote);
    }
}

void ClientMessageBus::closeConnection(Outcome outcome, const QString& reason)
{
    if (!m_transport)
        return;

    m_transport.reset();

    std::optional<PeerDataEx> connectedPeer;
    nx::Uuid remoteId;
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        connectedPeer = std::exchange(m_connectedPeer, std::nullopt);
        if (m_remote)
        {
            remoteId = m_remote->id;
            if (outcome != Outcome::closed)
            {
                m_remote->recentFailures.emplace_back(nx::utils::ElapsedTimerState::started);
                m_remote->lastOutcome = outcome;
            }
        }
        else
        {
            outcome = Outcome::closed; //< Removed: nobody waits for its errors.
        }
    }

    NX_DEBUG(this, "Connection to %1 closed: %2", remoteId, reason);

    if (connectedPeer)
        emit peerLost(connectedPeer->id, connectedPeer->peerType);

    // Unauthorized and forbidden are reported by the caller, which has the details.
    if (outcome == Outcome::handshakeError)
        emit remotePeerHandshakeError(remoteId);
    else if (outcome == Outcome::error)
        emit remotePeerError(remoteId);
}

void ClientMessageBus::sendCredentials()
{
    std::optional<nx::network::http::Credentials> credentials;
    std::optional<PeerDataEx> connectedPeer;
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        if (m_remote)
            credentials = m_remote->credentials;
        connectedPeer = m_connectedPeer;
    }

    // Kept for the next connection if there is none now.
    if (!m_transport || !connectedPeer || !credentials || credentials == m_serverCredentials)
        return;

    if (connectedPeer->protoVersion < kMinProtoVersionForCredentialsUpdate)
    {
        NX_DEBUG(this, "Server %1 is too old to be sent a credentials update", connectedPeer->id);
        return;
    }

    ec2::QnTransaction<UpdateCredentialsData> transaction{
        ec2::ApiCommand::updateCredentials, localPeer().id, {credentials->authToken.value}};
    const auto serialized = localPeer().dataFormat == Qn::SerializationFormat::json
        ? m_jsonTranSerializer->serializedTransactionWithoutHeader(transaction)
        : m_ubjsonTranSerializer->serializedTransactionWithoutHeader(transaction);
    m_transport->send(nx::Buffer(serialized));
    m_serverCredentials = credentials;
}

} // namespace nx::p2p::client
