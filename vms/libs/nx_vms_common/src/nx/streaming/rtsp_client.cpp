// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <QtCore/QtGlobal>

#if defined(Q_OS_LINUX)
    #include <sys/ioctl.h>
#endif

extern "C" {
#include <libavcodec/defs.h>
} // extern "C"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ranges>
#include <string_view>

#include <network/tcp_connection_priv.h>
#include <network/tcp_connection_processor.h>
#include <nx/branding.h>
#include <nx/network/http/auth_tools.h>
#include <nx/network/http/custom_headers.h>
#include <nx/network/http/http_client.h>
#include <nx/network/nettools.h>
#include <nx/network/rtsp/http_tunnel.h>
#include <nx/network/rtsp/rtsp_types.h>
#include <nx/network/url/url_parse_helper.h>
#include <nx/rtp/rtp.h>
#include <nx/streaming/mikey.h>
#include <nx/streaming/rtsp_client.h>
#include <nx/utils/datetime.h>
#include <nx/utils/log/log.h>
#include <nx/utils/std/algorithm.h>
#include <nx/utils/std_string_utils.h>
#include <nx/utils/uuid.h>
#include <nx/vms/api/types/streaming_protocol.h>
#include <nx/vms/auth/time_based_nonce_provider.h>
#include <rtsp/srtp_encryptor.h>
#include <utils/common/sleep.h>
#include <utils/common/synctime.h>

static const int TCP_RECEIVE_TIMEOUT_MS = 1000 * 5;
static const std::chrono::seconds kDefaultTcpConnectionTimeout(5);
static const int SDP_TRACK_STEP = 2;

static constexpr std::string_view kRtpAvpProfile = "RTP/AVP"; //< Plain RTP, RFC 3551.
static constexpr std::string_view kRtpSavpProfile = "RTP/SAVP"; //< SRTP, RFC 3711.
static constexpr std::string_view kRtpSavpfProfile = "RTP/SAVPF"; //< SRTP with feedback, RFC 5124.

using namespace std::chrono;

namespace {

const float kKeepAliveGuardInterval = 0.8f;
constexpr nx::rtsp::SrtpCryptoPolicy kAes128GcmPolicy{
    .encryptionAlgorithm = nx::rtsp::SrtpEncryptionAlgorithm::aesGcm,
    .encryptionKeyLength = nx::rtsp::kSrtpAes128KeyLen,
    .authenticationAlgorithm = nx::rtsp::SrtpAuthenticationAlgorithm::none,
    .authenticationKeyLength = 0,
    .authenticationTagLength = nx::rtsp::kSrtpAesGcmTagLen,
};

auto splitKeyValue(const QString& nameAndValue, QChar delimiter)
{
    QString key = nameAndValue;
    QString value;
    if (int position = nameAndValue.indexOf(delimiter); position >= 0)
    {
        key = nameAndValue.left(position);
        value = nameAndValue.mid(position + 1);
    }
    return std::make_tuple(key.trimmed(), value.trimmed());
};

bool equalsIgnoreCase(std::string_view left, std::string_view right)
{
    return nx::utils::stricmp(left, right) == 0;
}

bool isSecureProfile(std::string_view protocol)
{
    return equalsIgnoreCase(protocol, kRtpSavpProfile)
        || equalsIgnoreCase(protocol, kRtpSavpfProfile);
}

// Media lines that describe the same stream and so can't be set up separately.
bool isAlternative(const nx::rtp::Sdp::Media& left, const nx::rtp::Sdp::Media& right)
{
    return !left.control.isEmpty() && left.control == right.control
        && left.mediaType == right.mediaType && left.sendOnly == right.sendOnly;
}

bool isKeylessSrtp(
    const nx::rtp::Sdp::Media& media, const std::vector<std::string>& sessionSdpAttributes)
{
    return isSecureProfile(media.protocol)
        && !nx::streaming::rtsp::getMikeyPayload(media, sessionSdpAttributes);
}

// SRTP without MIKEY is usable only as plain RTP inside TLS; SDES keys are not supported.
bool isUsableMedia(const nx::rtp::Sdp::Media& media,
    const std::vector<std::string>& sessionSdpAttributes,
    bool isKeylessSrtpUsable)
{
    if (media.rtpmap.codecName.isEmpty())
        return false;
    if (!isKeylessSrtp(media, sessionSdpAttributes))
        return true;
    return isKeylessSrtpUsable
        && std::ranges::none_of(media.sdpAttributes,
            [](const QString& attribute) { return attribute.startsWith("a=crypto:"); });
}

bool isKeyManagementFailure(const QByteArray& response)
{
    nx::network::rtsp::RtspResponse rtspResponse;
    return rtspResponse.parse(nx::ConstBufferRefType(response.data(), response.size()))
        && static_cast<nx::network::rtsp::StatusCodeValue>(rtspResponse.statusLine.statusCode)
        == nx::network::rtsp::StatusCode::keyManagementFailure;
}

void configureUdpSocket(
    std::unique_ptr<nx::network::AbstractDatagramSocket>& socket,
    int recvBufferSize)
{
    socket->setRecvTimeout(500);
    if (recvBufferSize)
        socket->setRecvBufferSize(recvBufferSize);
    socket->setNonBlockingMode(true);
};

} // namespace

QString extractRtspParam(const QString& buffer, const QString& paramName);

int64_t nextRtspMessage(const uint8_t* data, int64_t size, int maxChannelNumber)
{
    int i = 0;
    for(; i < size - 1 && (data[i] != '$' || data[i + 1] > maxChannelNumber); i++);

    if (i == size - 1)
        i = size;

    const auto messageSize =
        QnTCPConnectionProcessor::isFullMessage(QByteArray::fromRawData((const char *)data, i));

    if (messageSize > 0)
        return messageSize;

    // return 0 if no message found, or size of message
    return i == size ? 0 : i;
}

//-------------------------------------------------------------------------------------------------
// QnRtspIoDevice

QnRtspIoDevice::QnRtspIoDevice(
    QnRtspClient* owner,
    nx::vms::api::RtpTransportType transport,
    quint16 mediaPort,
    quint16 rtcpPort)
    :
    m_owner(owner),
    m_remoteMediaPort(mediaPort),
    m_remoteRtcpPort(rtcpPort)
{
    if (m_remoteRtcpPort == 0 && m_remoteMediaPort != 0)
        m_remoteRtcpPort = m_remoteMediaPort + 1;
    setTransport(transport);
}

QnRtspIoDevice::~QnRtspIoDevice()
{
    if (m_transport == nx::vms::api::RtpTransportType::multicast)
    {
        if (m_udpSockets.mediaSocket)
            m_udpSockets.mediaSocket->leaveGroup(m_multicastAddress.toString().toStdString());
        if (m_udpSockets.rtcpSocket)
            m_udpSockets.rtcpSocket->leaveGroup(m_multicastAddress.toString().toStdString());
    }
}

void QnRtspIoDevice::bindToMulticastAddress(
    const QHostAddress& address,
    const nx::String& interfaceAddress)
{
    if (m_udpSockets.mediaSocket)
        m_udpSockets.mediaSocket->joinGroup(address, interfaceAddress.toStdString());
    if (m_udpSockets.rtcpSocket)
        m_udpSockets.rtcpSocket->joinGroup(address, interfaceAddress.toStdString());

    m_multicastAddress = address;
}

void QnRtspIoDevice::sendDummy()
{
    // If we're behind a NAT, send a few dummy UDP packets to the server.
    auto sendDummy = [this](nx::network::AbstractDatagramSocket* socket, int port)
    {
        if (!socket)
            return;

        uint32_t const dummy = 0xFEEDFACE;
        auto remoteEndpoint = nx::network::SocketAddress(m_hostAddress, port);
        if (!socket->setDestAddr(remoteEndpoint))
        {
            NX_WARNING(this, "Failed to set address for socket, host: %1, port: %2, error: %3",
                m_hostAddress, port, SystemError::getLastOSErrorText());
            return;
        }
        socket->send(&dummy, sizeof(dummy));
    };
    sendDummy(m_udpSockets.mediaSocket.get(), m_remoteMediaPort);
    sendDummy(m_udpSockets.rtcpSocket.get(), m_remoteRtcpPort);
}

qint64 QnRtspIoDevice::read(char *data, qint64 maxSize)
{
    int bytesRead;
    if (m_transport == nx::vms::api::RtpTransportType::tcp)
        bytesRead = m_owner->readBinaryResponse((quint8*) data, maxSize); // demux binary data from TCP socket
    else
        bytesRead = m_udpSockets.mediaSocket->recv(data, maxSize);

    m_owner->sendKeepAliveIfNeeded();
    if (m_transport == nx::vms::api::RtpTransportType::udp)
        processRtcpData();
    return bytesRead;
}

nx::network::AbstractCommunicatingSocket* QnRtspIoDevice::getMediaSocket()
{
    if (m_transport == nx::vms::api::RtpTransportType::tcp)
        return m_owner->m_tcpSock.get();
    else
        return m_udpSockets.mediaSocket.get();
}

void QnRtspIoDevice::shutdown()
{
    if (m_transport == nx::vms::api::RtpTransportType::tcp)
        m_owner->shutdown();
    else
        m_udpSockets.mediaSocket->shutdown();
}

bool QnRtspIoDevice::updateRemotePorts(quint16 mediaPort, quint16 rtcpPort)
{
    m_remoteMediaPort = mediaPort;
    m_remoteRtcpPort = rtcpPort;
    if (m_transport == nx::vms::api::RtpTransportType::multicast)
        return createMulticastSockets();
    return true;
}

bool QnRtspIoDevice::setTransport(nx::vms::api::RtpTransportType rtpTransport)
{
    if (m_transport == rtpTransport)
        return true;

    m_transport = rtpTransport;
    return updateSockets();
}

void QnRtspIoDevice::setSrtpSessions(std::shared_ptr<nx::rtsp::SrtpDecryptor> decryptor,
    std::shared_ptr<nx::rtsp::SrtpEncryptor> encryptor)
{
    m_srtpDecryptor = std::move(decryptor);
    m_srtpEncryptor = std::move(encryptor);
}

std::optional<std::uint32_t> QnRtspIoDevice::clientSsrc() const
{
    return m_srtpEncryptor ? m_srtpEncryptor->ssrc() : std::nullopt;
}

bool QnRtspIoDevice::sendRtcpReport()
{
    quint8 sendBuffer[MAX_RTCP_PACKET_SIZE];
    const auto clientSsrc = this->clientSsrc();
    const int reportSize = clientSsrc
        ? nx::rtp::buildClientRtcpReport(sendBuffer, MAX_RTCP_PACKET_SIZE, *clientSsrc)
        : nx::rtp::buildClientRtcpReport(sendBuffer, MAX_RTCP_PACKET_SIZE);
    if (reportSize <= 0)
        return false;

    if (!m_srtpEncryptor)
        return m_udpSockets.rtcpSocket->send(sendBuffer, reportSize) == reportSize;

    nx::utils::ByteArray encryptedReport;
    encryptedReport.write(reinterpret_cast<const char*>(sendBuffer), reportSize);
    if (!m_srtpEncryptor->encryptPacket(&encryptedReport, 0))
    {
        NX_WARNING(this, "Failed to encrypt outgoing SRTCP UDP packet");
        return false;
    }

    const int encryptedSize = (int) encryptedReport.size();
    return m_udpSockets.rtcpSocket->send(encryptedReport.data(), encryptedSize) == encryptedSize;
}

void QnRtspIoDevice::processRtcpData()
{
    quint8 rtcpBuffer[MAX_RTCP_PACKET_SIZE];
    bool rtcpReportAlreadySent = false;

    while (m_udpSockets.rtcpSocket->hasData())
    {
        nx::network::SocketAddress senderEndpoint;
        int bytesRead =
            m_udpSockets.rtcpSocket->recvFrom(rtcpBuffer, sizeof(rtcpBuffer), &senderEndpoint);
        if (bytesRead > 0)
        {
            if (!m_udpSockets.rtcpSocket->isConnected()
                && !m_udpSockets.rtcpSocket->setDestAddr(senderEndpoint))
            {
                NX_WARNING(this,
                    "Cannot set the RTCP destination address: %1",
                    SystemError::getLastOSErrorText());
            }

            if (m_srtpDecryptor)
            {
                const std::span<const quint8> rtcpPacket(rtcpBuffer, bytesRead);
                quint8 decryptedBuffer[MAX_RTCP_PACKET_SIZE];
                int decryptedSize = bytesRead;
                memcpy(decryptedBuffer, rtcpBuffer, bytesRead);
                const auto decryptResult =
                    m_srtpDecryptor->decryptPacket(decryptedBuffer, &decryptedSize);
                if (decryptResult == nx::rtsp::SrtpDecryptor::Result::success)
                {
                    memcpy(rtcpBuffer, decryptedBuffer, decryptedSize);
                    bytesRead = decryptedSize;
                }
                else if (!nx::rtp::isPlainRtcpCompoundPacket(rtcpPacket))
                {
                    NX_WARNING(this, "Failed to decrypt incoming SRTCP UDP packet");
                    continue;
                }
            }

            nx::rtp::RtcpSenderReport senderReport;
            if (senderReport.read(rtcpBuffer, bytesRead))
                m_senderReport = senderReport;
            rtcpReportAlreadySent = sendRtcpReport();
        }
    }

    if (m_forceRtcpReports && !rtcpReportAlreadySent)
    {
        if (!m_reportTimerStarted)
        {
            m_reportTimer.start();
            m_reportTimerStarted = true;
        }

        if (m_reportTimer.elapsed() > 5000)
        {
            auto remoteEndpoint = nx::network::SocketAddress(m_hostAddress, m_remoteRtcpPort);
            if (!m_udpSockets.rtcpSocket->setDestAddr(remoteEndpoint))
            {
                NX_WARNING(this,
                    "Cannot set the RTCP destination address: %1",
                    SystemError::getLastOSErrorText());
            }
            sendRtcpReport();

            m_reportTimer.restart();
        }
    }
}

std::unique_ptr<nx::network::AbstractDatagramSocket> QnRtspIoDevice::createMulticastSocket(int port)
{
    auto result = nx::network::SocketFactory::createDatagramSocket();
    result->setReuseAddrFlag(true);

    if (!result->bind(nx::network::SocketAddress(nx::network::HostAddress::anyHost, port)))
    {
        NX_WARNING(this, "Failed to bind multicast socket to port: %1, error: %2",
            port, SystemError::getLastOSErrorCode());
        return nullptr;
    }

    configureUdpSocket(result, m_owner->tcpRecvBufferSize());
    return result;
}

bool QnRtspIoDevice::createMulticastSockets()
{
    m_udpSockets.mediaSocket = createMulticastSocket(m_remoteMediaPort);
    m_udpSockets.rtcpSocket = createMulticastSocket(m_remoteRtcpPort);
    if (!m_udpSockets.mediaSocket || !m_udpSockets.rtcpSocket)
        return false;

    return true;
}

bool QnRtspIoDevice::updateSockets()
{
    if (m_transport == nx::vms::api::RtpTransportType::tcp)
    {
        m_udpSockets.mediaSocket.reset();
        m_udpSockets.rtcpSocket.reset();
        if (m_owner->m_tcpSock)
        {
            if (m_owner->tcpRecvBufferSize())
                m_owner->setTcpRecvBufferSize(m_owner->tcpRecvBufferSize());
        }
        return true;
    }

    if (m_transport == nx::vms::api::RtpTransportType::multicast)
        return createMulticastSockets();

    if (m_transport == nx::vms::api::RtpTransportType::udp)
    {
        if (!m_udpSockets.bind())
        {
            NX_WARNING(this, "Failed to bind UDP sockets");
            return false;
        }

        configureUdpSocket(m_udpSockets.mediaSocket, m_owner->tcpRecvBufferSize());
        configureUdpSocket(m_udpSockets.rtcpSocket, m_owner->tcpRecvBufferSize());
        return true;
    }
    return true;
}

QnRtspIoDevice::AddressInfo QnRtspIoDevice::mediaAddressInfo() const
{
    return addressInfo(m_remoteMediaPort);
}

QnRtspIoDevice::AddressInfo QnRtspIoDevice::rtcpAddressInfo() const
{
    return addressInfo(m_remoteRtcpPort);
}

QnRtspIoDevice::AddressInfo QnRtspIoDevice::addressInfo(int port) const
{
    AddressInfo info;
    info.transport = m_transport;
    info.address.address = m_transport == nx::vms::api::RtpTransportType::multicast
        ? nx::network::HostAddress(m_multicastAddress.toString().toStdString())
        : nx::network::HostAddress(m_hostAddress.toString());

    info.address.port = port;
    return info;
}

//-------------------------------------------------------------------------------------------------
// QnRtspClient

QnRtspClient::QnRtspClient(
    const Config& config)
    :
    m_config(config),
    m_csec(1),
    m_transport(nx::vms::api::RtpTransportType::udp),
    m_selectedAudioChannel(0),
    m_startTime(DATETIME_NOW),
    m_openedTime(AV_NOPTS_VALUE),
    m_endTime(AV_NOPTS_VALUE),
    m_scale(1.0),
    m_tcpTimeout(10 * 1000),
    m_userAgent(nx::network::http::userAgentString()),
    m_defaultAuthScheme(nx::network::http::header::AuthScheme::basic)
{
    m_responseBuffer = new quint8[kResponseBufferLength];
    m_responseBufferLen = 0;
    m_tcpConnectionTimeout = kDefaultTcpConnectionTimeout;
}

QnRtspClient::~QnRtspClient()
{
    stop();
    delete [] m_responseBuffer;
}

void QnRtspClient::setFormat(const Format format)
{
    if (m_format == format)
        return;

    if (format == Format::NxProprietary)
        setAdditionAttribute(Qn::EC2_INTERNAL_RTP_FORMAT, "1");
    else
        removeAdditionAttribute(Qn::EC2_INTERNAL_RTP_FORMAT);

    m_format = format;
}

bool QnRtspClient::parseSDP(const QByteArray& response)
{
    int sdpIndex = response.indexOf(QLatin1String("\r\n\r\n"));
    if (sdpIndex < 0)
    {
        NX_WARNING(this, "Invalid DESCRIBE response, SDP delimiter not found: [%1]", response);
        return false;
    }

    m_sdp.parse(QString(response.mid(sdpIndex + 4)));

    // The media of a tunnel is always interleaved into it.
    if (!isTunnel() && m_sdp.media.size() > 0 && m_sdp.media[0].connectionAddress.isMulticast())
        m_transport = nx::vms::api::RtpTransportType::multicast;

    const bool isSecureUrl = nx::vms::api::streaming_protocol::isSecureUrl(m_url);
    for (auto& stream: selectStreamMedia(m_sdp, isSecureUrl, m_isDirectTlsConnection, m_transport))
    {
        auto& track =
            m_sdpTracks.emplace_back(stream.media, this, m_transport, stream.media.serverPort);
        track.secureAlternative = std::move(stream.secureAlternative);
    }

    std::erase_if(m_sdpTracks,
        [this](const QnRtspClient::SDPTrackInfo& track)
        {
            if (m_config.backChannelAudioOnly
                && track.sdpMedia.mediaType != nx::rtp::Sdp::MediaType::Audio)
                return true; //< Remove non audio tracks for back audio channel.
            return m_config.backChannelAudioOnly != track.sdpMedia.sendOnly;
        });

    if (m_sdpTracks.size() <= 0)
    {
        NX_WARNING(this, "Invalid DESCRIBE response, no relevant media track found: [%1]",
            response);
        return false;
    }

    return true;
}

std::vector<QnRtspClient::StreamMedia> QnRtspClient::selectStreamMedia(const nx::rtp::Sdp& sdp,
    bool isSecureScheme,
    bool isDirectTlsConnection,
    nx::vms::api::RtpTransportType transport)
{
    // Interleaved RTP is protected by TLS. Automatic transport tries TCP first.
    const bool isInterleaved = transport == nx::vms::api::RtpTransportType::tcp
        || transport == nx::vms::api::RtpTransportType::automatic;
    const bool preferSecure = isSecureScheme && !(isDirectTlsConnection && isInterleaved);
    const bool isKeylessSrtpUsable = isDirectTlsConnection && isInterleaved;

    // Usable media lines of each stream, in the SDP order.
    std::vector<std::vector<const nx::rtp::Sdp::Media*>> streams;
    size_t usableMediaCount = 0;
    for (const auto& media: sdp.media)
    {
        if (!isUsableMedia(media, sdp.sdpAttributes, isKeylessSrtpUsable))
            continue;

        ++usableMediaCount;
        const auto stream = std::ranges::find_if(streams,
            [&media](const auto& stream) { return isAlternative(*stream.front(), media); });
        if (stream == streams.end())
            streams.push_back({&media});
        else
            stream->push_back(&media);
    }
    NX_DEBUG(NX_SCOPE_TAG, "Use %1 of %2 SDP media", usableMediaCount, sdp.media.size());

    std::vector<StreamMedia> result;
    for (auto& stream: streams)
    {
        // The first media of the preferred security is selected, else the first media.
        std::ranges::stable_partition(stream,
            [&](const nx::rtp::Sdp::Media* media)
            { return isSecureProfile(media->protocol) == preferSecure; });
        const nx::rtp::Sdp::Media* media = stream.front();
        if (stream.size() > 1)
        {
            NX_DEBUG(NX_SCOPE_TAG,
                "Select %1 of %2 alternative SDP media for %3",
                media->protocol,
                stream.size(),
                media->control);
        }

        const auto isKeyedSrtp = [&sdp](const nx::rtp::Sdp::Media* media)
        {
            return nx::streaming::rtsp::getMikeyPayload(*media, sdp.sdpAttributes).has_value();
        };
        std::optional<nx::rtp::Sdp::Media> secureAlternative;
        if (isSecureScheme && !isKeyedSrtp(media))
        {
            const auto secure = std::ranges::find_if(stream | std::views::drop(1), isKeyedSrtp);
            if (secure != stream.end())
                secureAlternative = **secure;
        }
        result.push_back({*media, std::move(secureAlternative)});
    }
    return result;
}

void QnRtspClient::parseRangeHeader(const QString& rangeStr)
{
    if (nx::network::rtsp::header::Range range; range.parse(rangeStr.toStdString()))
    {
        m_startTime = range.startUs.value_or(DATETIME_NOW);
        m_endTime = range.endUs.value_or(AV_NOPTS_VALUE);
    }
}

bool QnRtspClient::isTunnel() const
{
    return nx::network::http::isUrlScheme(m_url.scheme());
}

nx::Url QnRtspClient::requestUrl() const
{
    if (!isTunnel())
        return m_url;

    // RTSP inside the tunnel addresses the stream by rtsp://, the HTTP URL addresses the tunnel.
    nx::Url url = m_url;
    url.setPort(nx::network::url::getEndpoint(m_url).port);
    url.setScheme(nx::network::rtsp::kUrlSchemeName);
    return url;
}

CameraDiagnostics::Result QnRtspClient::openTunnel(const nx::Url& url)
{
    if (m_proxySocket || m_proxyAddress)
    {
        NX_DEBUG(this, "RTSP over HTTP can't be used through a proxy: %1", url);
        return CameraDiagnostics::UnsupportedProtocolResult(url, url.scheme());
    }

    auto tunnel = nx::network::rtsp::openHttpTunnel(url,
        m_credentials,
        nx::network::ssl::kAcceptAnyCertificate,
        m_tcpConnectionTimeout,
        m_tcpTimeout);
    if (!tunnel)
    {
        using nx::network::rtsp::HttpTunnelError;
        const int port = nx::network::url::getEndpoint(url).port;
        switch (tunnel.error())
        {
            case HttpTunnelError::unreachable:
                return CameraDiagnostics::CannotOpenCameraMediaPortResult(url, port);
            case HttpTunnelError::connectionLost:
                return CameraDiagnostics::ConnectionClosedUnexpectedlyResult(url.host(), port);
            case HttpTunnelError::unauthorized:
                return CameraDiagnostics::NotAuthorisedResult(url);
            case HttpTunnelError::notSupported:
                return CameraDiagnostics::UnsupportedProtocolResult(url, url.scheme());
        }
        NX_ASSERT(false, "Unexpected tunnel error %1", static_cast<int>(tunnel.error()));
        return CameraDiagnostics::UnsupportedProtocolResult(url, url.scheme());
    }

    setTcpSocket(std::move(*tunnel));

    // The media can only be interleaved into the tunnel.
    m_transport = nx::vms::api::RtpTransportType::tcp;
    return CameraDiagnostics::NoErrorResult();
}

void QnRtspClient::setTcpSocket(std::unique_ptr<nx::network::AbstractStreamSocket> socket)
{
    NX_MUTEX_LOCKER lock(&m_socketMutex);
    m_tcpSock = std::move(socket);
}

CameraDiagnostics::Result QnRtspClient::open(const nx::Url& url, qint64 startTime)
{
    /*
     * Our own client uses CSEQ. This value is put to the media packets and player check whether it get old or new value
     * after the seek.
     */
    if (!m_additionAttrs.contains(Qn::EC2_INTERNAL_RTP_FORMAT))
        m_csec = 1;

    m_actualTransport.reset();

    if (startTime != AV_NOPTS_VALUE)
        m_openedTime = startTime;

    m_SessionId.clear();
    m_url = url;
    m_responseBufferLen = 0;
    m_nonceCount = 0;
    m_isProxyAuthorizationRequired = false;
    if (m_defaultAuthScheme == nx::network::http::header::AuthScheme::basic)
        m_responseAuthenticate = nx::network::http::header::WWWAuthenticate(m_defaultAuthScheme);
    else
        m_responseAuthenticate.reset();

    if (!isTunnel() && !nx::network::rtsp::isUrlScheme(m_url.scheme()))
    {
        return CameraDiagnostics::UnsupportedProtocolResult(m_url, m_url.scheme());
    }
    const bool isSslRequired = nx::vms::api::streaming_protocol::isSecureUrl(m_url);

    if (!NX_ASSERT(!m_credentials.authToken.isBearerToken() || isSslRequired, "Url: %1", m_url))
    {
        return CameraDiagnostics::RequestFailedResult(m_url.toString(),
            "Bearer token authorization can't be used with insecure url scheme.");
    }

    m_isDirectTlsConnection = isSslRequired && !m_proxySocket && !m_proxyAddress;
    if (isTunnel())
    {
        if (auto result = openTunnel(url); !result)
            return result;
    }
    else if (m_proxySocket)
    {
        setTcpSocket(std::move(m_proxySocket));
    }
    else
    {
        setTcpSocket(nx::network::SocketFactory::createStreamSocket(
            nx::network::ssl::kAcceptAnyCertificate, isSslRequired, m_natTraversal));

        m_tcpSock->setRecvTimeout(TCP_RECEIVE_TIMEOUT_MS);
        const nx::network::SocketAddress targetAddress =
            m_proxyAddress.value_or(nx::network::url::getEndpoint(m_url));

        if (!m_tcpSock->connect(targetAddress, m_tcpConnectionTimeout))
            return CameraDiagnostics::CannotOpenCameraMediaPortResult(url, targetAddress.port);
    }

    m_tcpSock->setNoDelay(true);
    m_tcpSock->setRecvTimeout(m_tcpTimeout);
    m_tcpSock->setSendTimeout(m_tcpTimeout);

    if (m_playNowMode)
    {
        m_actualTransport = m_transport == nx::vms::api::RtpTransportType::automatic
            ? nx::vms::api::RtpTransportType::tcp
            : m_transport;
        m_contentBase = requestUrl().toString();
        return CameraDiagnostics::NoErrorResult();
    }

    if (m_doSendOptions)
    {
        auto result = sendOptions();
        if (!result)
        {
            stop();
            return result;
        }
    }

    auto result = sendDescribe();
    if (result)
        NX_DEBUG(this, "Successfully opened RTSP stream %1", m_url);

    return result;
}

CameraDiagnostics::Result QnRtspClient::sendDescribe()
{
    QByteArray response;
    const auto result = sendRequestAndReceiveResponse(createDescribeRequest(), response);
    if (!result)
    {
        stop();
        return result;
    }

    QString rangeStr = extractRtspParam(QLatin1String(response), QLatin1String("Range:"));
    if (!rangeStr.isEmpty())
        parseRangeHeader(rangeStr);

    if (!parseSDP(response))
    {
        stop();
        return CameraDiagnostics::NoMediaTrackResult(m_url);
    }

    m_contentBase = parseContentBase(response);
    return CameraDiagnostics::NoErrorResult();
}

QString QnRtspClient::parseContentBase(const QString& response)
{
    /*
     * RFC2326
     * 1. The RTSP Content-Base field.
     * 2. The RTSP Content-Location field.
     * 3. The RTSP request URL.
     * If this attribute contains only an asterisk (*), then the URL is
     * treated as if it were an empty embedded URL, and thus inherits the
     * entire base URL.
    */
    QString contentBase = extractRtspParam(response, "Content-Base:");
    if (!contentBase.isEmpty())
    {
        if (nx::Url(contentBase).isValid())
            return contentBase;
        NX_DEBUG(this, "Invalid Content-Base url: [%1], ignore it", contentBase);
    }

    contentBase = extractRtspParam(response, "Content-Location:");
    if (!contentBase.isEmpty())
    {
        if (nx::Url(contentBase).isValid())
            return contentBase;
        NX_DEBUG(this, "Invalid Content-Location url: [%1], ignore it", contentBase);
    }

    return requestUrl().toString(); // TODO remove url params?
}

bool QnRtspClient::play(qint64 positionStart, qint64 positionEnd, double scale)
{
    if (!m_playNowMode && !sendSetup())
    {
        NX_WARNING(this, "Failed to send SETUP command");
        m_sdpTracks.clear();
        return false;
    }

    if (!sendPlay(positionStart, positionEnd, scale))
    {
        m_sdpTracks.clear();
        return false;
    }

    return true;
}

bool QnRtspClient::stop()
{
    NX_MUTEX_LOCKER lock(&m_socketMutex);
    m_tcpSock.reset();
    NX_VERBOSE(this, "Reset tcp socket");
    return true;
}

void QnRtspClient::shutdown()
{
    NX_MUTEX_LOCKER lock(&m_socketMutex);
    if (m_tcpSock)
    {
        NX_VERBOSE(this, "Shutdown tcp socket");
        m_tcpSock->shutdown();
    }
}

bool QnRtspClient::isOpened() const
{
    NX_MUTEX_LOCKER lock(&m_socketMutex);
    return m_tcpSock && m_tcpSock->isConnected();
}

unsigned int QnRtspClient::sessionTimeoutMs()
{
    return duration_cast<milliseconds>(m_keepAliveTimeOut).count();
}

const nx::rtp::Sdp& QnRtspClient::getSdp() const
{
    return m_sdp;
}

void QnRtspClient::setPreferredMap(const nx::rtp::Sdp::RtpMap& map)
{
    m_sdp.preferredMap = map;
}

void QnRtspClient::fillRequestAuthorizationByResponseAuthenticate(
    nx::network::http::Request* request)
{
    using namespace nx::network::http;
    const char* headerName =
        m_isProxyAuthorizationRequired ? header::kProxyAuthorization : header::Authorization::NAME;
    if (m_responseAuthenticate->authScheme == header::AuthScheme::digest)
    {
        header::DigestAuthorization authorization;
        if (calcDigestResponse(request->requestLine.method,
                m_credentials,
                requestUrl().toStdString(),
                *m_responseAuthenticate,
                &authorization,
                ++m_nonceCount))
        {
            insertOrReplaceHeader(
                &request->headers, HttpHeader(headerName, authorization.serialized()));
        }
        return;
    }
    if (m_responseAuthenticate->authScheme == header::AuthScheme::basic)
    {
        const auto& token = m_credentials.authToken;
        if (token.isPassword() || token.empty())
        {
            insertOrReplaceHeader(&request->headers,
                HttpHeader(headerName,
                    header::BasicAuthorization(m_credentials.username, token.value).serialized()));
        }
    }
}

void QnRtspClient::fillRequestAuthorization(nx::network::http::Request* request)
{
    using namespace nx::network::http;
    const auto& token = m_credentials.authToken;

    // Avoid setting auth headers when credentials are empty.
    if (token.empty() && m_credentials.username.empty())
        return;

    if (token.isBearerToken())
    {
        insertOrReplaceHeader(&request->headers,
            HttpHeader(header::Authorization::NAME,
                header::BearerAuthorization(token.value).serialized()));
        return;
    }
    if (m_responseAuthenticate)
    {
        fillRequestAuthorizationByResponseAuthenticate(request);
        return;
    }
    if (m_config.shouldGuessAuthDigest && (token.isPassword() || token.empty()))
    {
        // Trying to "guess" authentication header.
        // It is used in the client/server conversations,
        // since client can effectively predict nonce and realm.
        QAuthenticator auth;
        auth.setUser(nx::toString(m_credentials.username));
        auth.setPassword(nx::toString(token.value));

        using namespace nx::network::http;

        header::DigestAuthorization authorization;
        header::WWWAuthenticate authHeader(header::AuthScheme::digest);
        authHeader.params["realm"] = nx::network::AppInfo::realm();
        authHeader.params["nonce"] = TimeBasedNonceProvider::generateTimeBasedNonce();

        const auto calcRes = calcDigestResponse(
            request->requestLine.method,
            auth,
            request->requestLine.url.toStdString(),
            authHeader,
            &authorization);
        if (calcRes)
        {
            insertOrReplaceHeader(&request->headers,
                HttpHeader(header::Authorization::NAME, authorization.serialized()));
        }
    }
}

void QnRtspClient::addCommonHeaders(nx::network::http::HttpHeaders& headers)
{
    nx::network::http::insertOrReplaceHeader(
        &headers, nx::network::http::HttpHeader("CSeq", QByteArray::number(m_csec++)));
    nx::network::http::insertOrReplaceHeader(
        &headers, nx::network::http::HttpHeader("User-Agent", m_userAgent));
    nx::network::http::insertOrReplaceHeader(
        &headers,
        nx::network::http::HttpHeader(
            "Host",
            nx::network::url::getEndpoint(m_url).toString()));
}

void QnRtspClient::addAdditionalHeaders(
    std::string_view requestName, nx::network::http::HttpHeaders* outHeaders)
{
    for (const auto& header: m_additionalHeaders[std::string(requestName)])
        nx::network::http::insertOrReplaceHeader(outHeaders, header);
}

nx::network::http::Request QnRtspClient::createDescribeRequest()
{
    m_sdpTracks.clear();

    nx::network::http::Request request;
    request.requestLine.method = kDescribeCommand;
    request.requestLine.url = requestUrl();
    request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(request.headers);
    request.headers.insert( nx::network::http::HttpHeader( "Accept", "application/sdp" ) );
    if( m_openedTime != AV_NOPTS_VALUE )
        addRangeHeader( &request, m_openedTime, AV_NOPTS_VALUE );
    addAdditionAttrs( &request );
    return request;
}

bool QnRtspClient::sendRequestInternal(nx::network::http::Request&& request)
{
    if (!m_tcpSock)
        return false;

    fillRequestAuthorization(&request);
    addAdditionAttrs(&request);
    nx::Buffer requestBuf;
    request.serialize( &requestBuf );
    return m_tcpSock->send(requestBuf.data(), requestBuf.size()) > 0;
}

CameraDiagnostics::Result QnRtspClient::sendOptions()
{
    nx::network::http::Request request;
    request.requestLine.method = kOptionsCommand;
    request.requestLine.url = requestUrl();
    request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(request.headers);
    QByteArray response;
    const auto result = sendRequestAndReceiveResponse(std::move(request), response);
    if (!result)
        NX_DEBUG(this, "OPTIONS request failed for URL %1", request.requestLine.url);

    QString allowedMethods = extractRtspParam(QLatin1String(response), QLatin1String("Public:"));
    m_keepAliveSupported = allowedMethods.contains("GET_PARAMETER");
    if (!m_keepAliveSupported)
    {
        NX_DEBUG(this, "GET_PARAMETER method not allowed, disable keep alive, public methods: %1",
            allowedMethods);
    }

    if (m_format == Format::Auto)
    {
        QString server = extractRtspParam(QLatin1String(response), QLatin1String("Server:"));
        if (server.contains(nx::branding::vmsName()))
            setAdditionAttribute(Qn::EC2_INTERNAL_RTP_FORMAT, "1");
        else
            removeAdditionAttribute(Qn::EC2_INTERNAL_RTP_FORMAT);
    }

    return result;
}

uint32_t QnRtspClient::getTrackCount(nx::rtp::Sdp::MediaType mediaType) const
{
    uint32_t result = 0;
    for (const auto& track: m_sdpTracks)
    {
        if (track.sdpMedia.mediaType == mediaType)
            ++result;
    }
    return result;
}

QStringList QnRtspClient::getSdpByType(nx::rtp::Sdp::MediaType mediaType) const
{
    for (const auto& track: m_sdpTracks)
    {
        if (track.sdpMedia.mediaType == mediaType)
            return track.sdpMedia.sdpAttributes;
    }
    return QStringList();
}

void QnRtspClient::registerRTPChannel(int rtpNum, int rtcpNum, int trackIndex)
{
    m_rtpToTrack.resize(std::max(rtpNum, rtcpNum) + 1);
    m_rtpToTrack[rtpNum].trackIndex = trackIndex;
    m_rtpToTrack[rtcpNum].trackIndex = trackIndex;
    m_rtpToTrack[rtcpNum].isRtcp = true;
}

std::optional<QnRtspClient::SetupRequest> QnRtspClient::createSetupRequest(const nx::Url& setupUrl,
    SDPTrackInfo& track,
    int trackIndex,
    const nx::streaming::rtsp::MikeyData* mikey,
    nx::vms::api::RtpTransportType transport)
{
    SetupRequest result;

    result.request.requestLine.method = kSetupCommand;
    result.request.requestLine.url = setupUrl;
    result.request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(result.request.headers);

    // Generating transport header.
    std::string_view profile = kRtpAvpProfile;
    if (equalsIgnoreCase(track.sdpMedia.protocol, kRtpSavpProfile))
        profile = kRtpSavpProfile;
    else if (equalsIgnoreCase(track.sdpMedia.protocol, kRtpSavpfProfile))
        profile = kRtpSavpfProfile;
    nx::String transportStr = nx::String(profile) + "/";
    transportStr += transport == nx::vms::api::RtpTransportType::tcp ? "TCP" : "UDP";

    transportStr +=
        transport == nx::vms::api::RtpTransportType::multicast ? ";multicast;" : ";unicast;";

    if (!track.ioDevice->setTransport(transport))
        return std::nullopt;

    if (transport != nx::vms::api::RtpTransportType::tcp)
    {
        transportStr +=
            transport == nx::vms::api::RtpTransportType::multicast ? "port=" : "client_port=";

        transportStr += track.ioDevice->getUdpSockets().getPortsString();
    }
    else
    {
        track.interleaved =
            QPair<int, int>(trackIndex * SDP_TRACK_STEP, trackIndex * SDP_TRACK_STEP + 1);
        transportStr += nx::String("interleaved=") + nx::String::number(track.interleaved.first)
            + "-" + nx::String::number(track.interleaved.second);
    }
    result.request.headers.insert(nx::network::http::HttpHeader("Transport", transportStr));

    if (mikey)
    {
        result.request.headers.insert(
            nx::network::http::HttpHeader("KeyMgmt", mikey->keyMgmtHeader));
        result.srtpDecryptor = std::make_shared<nx::rtsp::SrtpDecryptor>();
        if (!result.srtpDecryptor->init(mikey->encryptionData.server))
            return std::nullopt;
        result.srtpEncryptor = std::make_shared<nx::rtsp::SrtpEncryptor>();
        if (!result.srtpEncryptor->init(mikey->encryptionData.client))
            return std::nullopt;
    }

    if (!m_SessionId.isEmpty())
    {
        result.request.headers.insert(
            nx::network::http::HttpHeader("Session", m_SessionId.toLatin1()));
    }

    return result;
}

std::expected<QnRtspClient::SetupResult, CameraDiagnostics::Result> QnRtspClient::
    sendSetupWithTransport(const nx::Url& setupUrl,
        SDPTrackInfo& track,
        int trackIndex,
        nx::vms::api::RtpTransportType transport)
{
    const auto mikeyPayload =
        nx::streaming::rtsp::getMikeyPayload(track.sdpMedia, m_sdp.sdpAttributes);

    SetupResult result;
    auto sendSetupRequest = [&](const std::optional<nx::streaming::rtsp::MikeyData>& mikey)
        -> CameraDiagnostics::Result
    {
        result.srtpDecryptor.reset();
        result.srtpEncryptor.reset();
        auto setupRequest =
            createSetupRequest(setupUrl, track, trackIndex, mikey ? &*mikey : nullptr, transport);
        if (!setupRequest)
        {
            return CameraDiagnostics::Result(
                CameraDiagnostics::ErrorCode::cannotConfigureMediaStream);
        }

        result.srtpDecryptor = std::move(setupRequest->srtpDecryptor);
        result.srtpEncryptor = std::move(setupRequest->srtpEncryptor);
        result.response.clear();
        return sendRequestAndReceiveResponse(std::move(setupRequest->request), result.response);
    };

    std::optional<nx::streaming::rtsp::MikeyData> mikey;
    std::optional<nx::rtsp::SrtpCryptoPolicy> standardCryptoPolicy;
    if (mikeyPayload)
    {
        mikey = nx::streaming::rtsp::makeStandardMikey(*mikeyPayload, setupUrl);
        if (!mikey) //< Invalid mikey payload or unsupported crypto policy.
        {
            NX_VERBOSE(this,
                "Failed to create standard MIKEY data for SDP track %1, use client-managed",
                trackIndex);
            mikey = nx::streaming::rtsp::makeClientManagedMikey(setupUrl);
            if (!mikey) // Unsupported crypto policy.
            {
                NX_WARNING(this, "Failed to create MIKEY data for SDP track %1", trackIndex);
                return std::unexpected(CameraDiagnostics::CameraInvalidParams(
                    "Unsupported SRTP crypto policy in SDP"));
            }
        }
        else
        {
            standardCryptoPolicy = mikey->encryptionData.server.policy;
        }
    }

    auto setupResult = sendSetupRequest(mikey);

    if (!setupResult && isKeyManagementFailure(result.response) && result.srtpDecryptor
        && standardCryptoPolicy)
    {
        // Old Axis cameras SRTP key management specification:
        // https://developer.axis.com/video-streaming-and-recording/video-streaming
        // /reference/SRTP-implementation-specification/
        // require to use client key and ignore server key
        NX_VERBOSE(this, "Standard MIKEY SETUP failed with 463, retry client-managed MIKEY");
        mikey = nx::streaming::rtsp::makeClientManagedMikey(setupUrl, *standardCryptoPolicy);
        if (!mikey)
            return std::unexpected(setupResult);
        setupResult = sendSetupRequest(mikey);
    }

    if (!setupResult && isKeyManagementFailure(result.response) && result.srtpDecryptor && mikey
        && mikeyPayload)
    {
        // AXIS P4705-PLVE advertises AES-CM in the server MIKEY message returned in SDP, but
        // rejects client-managed AES-CM and accepts AES-128-GCM in the SETUP KeyMgmt header.
        NX_VERBOSE(this, "Client-managed MIKEY SETUP failed with 463, retry AES-128-GCM");
        mikey = nx::streaming::rtsp::makeClientManagedMikey(setupUrl, kAes128GcmPolicy);
        if (!mikey)
            return std::unexpected(setupResult);
        setupResult = sendSetupRequest(mikey);
    }

    if (!setupResult)
        return std::unexpected(setupResult);

    return result;
}

CameraDiagnostics::Result QnRtspClient::sendSetup()
{
    if (!m_tcpSock)
        return CameraDiagnostics::ConnectionClosedUnexpectedlyResult(
            m_url.host(), m_url.port(nx::network::rtsp::DEFAULT_RTSP_PORT));
    const nx::String localAddress = m_tcpSock->getLocalAddress().address.toString();

    using namespace nx::streaming;

    if (m_sdpTracks.empty())
    {
        NX_WARNING(this, "Failed to start rtsp session, empty SDP");
        return CameraDiagnostics::NoMediaTrackResult(m_url);
    }
    m_keepAliveTimeOut = std::chrono::seconds(60);
    int audioNum = 0;
    for (uint32_t i = 0; i < m_sdpTracks.size(); ++i)
    {
        auto& track = m_sdpTracks[i];
        const QString codecName = track.sdpMedia.rtpmap.codecName;

        const bool isAdditionalSupportedCodec = codecName == nx::rtp::kFfmpegMetadataCodecName
            || m_additionalSupportedCodecs.find(codecName) != m_additionalSupportedCodecs.cend();

        if (!isMediaTypeEnabled(track.sdpMedia.mediaType))
            continue;

        if (track.sdpMedia.mediaType == nx::rtp::Sdp::MediaType::Audio)
        {
            if (audioNum++ != m_selectedAudioChannel)
                continue;
        }
        else if (track.sdpMedia.mediaType != nx::rtp::Sdp::MediaType::Video && !isAdditionalSupportedCodec)
        {
            continue; // skip unknown metadata e.t.c
        }

        if (track.setupSuccess)
            continue;

        const auto relativeSetupUrl =
            track.sdpMedia.control == "*" ? nx::Url() : nx::Url(track.sdpMedia.control);
        nx::Url setupUrl = relativeSetupUrl;
        if (relativeSetupUrl.isRelative())
        {
            // SETUP postfix should be written after url query params. It's invalid url,
            // but it's required according to RTSP standard.
            setupUrl = nx::Url(m_contentBase
                + ((m_contentBase.endsWith(lit("/")) || relativeSetupUrl.isEmpty()) //
                        ? lit("")
                        : lit("/"))
                + relativeSetupUrl.toString());
        }
        const bool isTransportProbe =
            !m_actualTransport && m_transport == nx::vms::api::RtpTransportType::automatic;
        auto setupTransport =
            m_actualTransport.value_or(m_transport == nx::vms::api::RtpTransportType::automatic
                    ? nx::vms::api::RtpTransportType::tcp
                    : m_transport);
        const auto switchToSecureAlternative = [this, &track]()
        {
            if (!track.secureAlternative)
                return false;
            NX_DEBUG(this,
                "Use %1 SDP media instead of %2 for %3",
                track.secureAlternative->protocol,
                track.sdpMedia.protocol,
                track.sdpMedia.control);
            track.sdpMedia = *std::exchange(track.secureAlternative, std::nullopt);
            return true;
        };

        // SRTP without a key is plain RTP, protected only inside TLS.
        const auto canSetupOver = [this, &track](nx::vms::api::RtpTransportType transport)
        {
            return transport == nx::vms::api::RtpTransportType::tcp
                || !isKeylessSrtp(track.sdpMedia, m_sdp.sdpAttributes);
        };

        // Plain RTP is used only if it is interleaved into the TLS connection.
        if (setupTransport != nx::vms::api::RtpTransportType::tcp)
            switchToSecureAlternative();
        if (!canSetupOver(setupTransport))
        {
            return CameraDiagnostics::UnsupportedProtocolResult(
                m_url, nx::format("RTP over %1 without SRTP", setupTransport).toQString());
        }
        auto setupResult = sendSetupWithTransport(setupUrl, track, i, setupTransport);

        // The device may accept only SRTP.
        if (!setupResult && setupTransport == nx::vms::api::RtpTransportType::tcp
            && switchToSecureAlternative())
        {
            setupResult = sendSetupWithTransport(setupUrl, track, i, setupTransport);
        }

        if (!setupResult && isTransportProbe)
        {
            setupTransport = nx::vms::api::RtpTransportType::udp;
            switchToSecureAlternative();
            if (canSetupOver(setupTransport))
                setupResult = sendSetupWithTransport(setupUrl, track, i, setupTransport);
        }

        if (!setupResult)
            return setupResult.error();

        // Some answer RTP/AVP, others RTP/SAVP.
        if (isKeylessSrtp(track.sdpMedia, m_sdp.sdpAttributes))
        {
            NX_DEBUG(this,
                "SDP media %1 is SRTP without a key, receive plain RTP inside TLS: %2",
                i,
                extractRtspParam(setupResult->response, "Transport:"));
        }

        track.srtpDecryptor = std::move(setupResult->srtpDecryptor);
        track.srtpEncryptor = std::move(setupResult->srtpEncryptor);
        track.ioDevice->setSrtpSessions(track.srtpDecryptor, track.srtpEncryptor);

        if (nx::vms::api::streaming_protocol::isSecureUrl(m_url)
            && !isEncrypted(track, setupTransport, m_isDirectTlsConnection))
        {
            NX_WARNING(this,
                "%1 SDP media %2 of %3 is received over %4 without SRTP",
                track.sdpMedia.mediaType,
                i,
                m_url,
                setupTransport);
            if (m_unencryptedMediaPolicy == UnencryptedMediaPolicy::reject)
            {
                return CameraDiagnostics::UnsupportedProtocolResult(
                    m_url, nx::format("RTP over %1 without SRTP", setupTransport).toQString());
            }
        }

        if (!parseSetupResponse(setupResult->response, &track, i))
            return CameraDiagnostics::RequestFailedResult(
                setupUrl.toString(), "Can't open RTSP stream: SETUP request has been failed");
        m_actualTransport = setupTransport;
        track.setupSuccess = true;

        if (m_transport == nx::vms::api::RtpTransportType::multicast)
            track.ioDevice->bindToMulticastAddress(track.sdpMedia.connectionAddress, localAddress);

        updateTransportHeader(setupResult->response);

        if (setupTransport == nx::vms::api::RtpTransportType::udp)
            track.ioDevice->sendDummy(); //< NAT traversal.
    }

    if (!m_actualTransport)
        return CameraDiagnostics::NoMediaTrackResult(m_url);
    return CameraDiagnostics::NoErrorResult();
}

bool QnRtspClient::parseSetupResponse(const QString& response, SDPTrackInfo* track, int trackIndex)
{
    QString sessionParam = extractRtspParam(response, QLatin1String("Session:"));
    bool isFirstParam = true;
    for (const auto& parameter: sessionParam.split(';', Qt::SkipEmptyParts))
    {
        const auto [key, value] = splitKeyValue(parameter.trimmed(), '=');
        if (key.toLower() == "timeout")
        {
            const auto timeoutSec = value.toInt();
            if (timeoutSec > 0 && timeoutSec < 5000)
            {
                m_keepAliveTimeOut = seconds(timeoutSec);
                NX_DEBUG(this,
                    "Session timeout specified: %1", duration_cast<seconds>(m_keepAliveTimeOut));
            }
            else
            {
                NX_DEBUG(this,
                    "Invalid session timeout specified: [%1], will used %2 seconds",
                    value, duration_cast<seconds>(m_keepAliveTimeOut));
            }
        }
        else if (isFirstParam)
        {
            m_SessionId = key;
            isFirstParam = false;
        }
    }

    QString transportParam = extractRtspParam(response, "Transport:");

    for (const auto& parameter: transportParam.split(';', Qt::SkipEmptyParts))
    {
        const auto [key, value] = splitKeyValue(parameter.trimmed().toLower(), '=');
        if (key.isEmpty() || value.isEmpty())
            continue;
        auto [part1, part2] = splitKeyValue(value, '-'); //< Used for range parameters.

        if (key == "ssrc")
        {
            bool ok;
            track->ioDevice->setSSRC((quint32)value.toLongLong(&ok, 16));
        }
        else if (key == "interleaved")
        {
            track->interleaved = {part1.toInt(),
                part2.isEmpty() ? part1.toInt() + 1 : part2.toInt()};
            registerRTPChannel(track->interleaved.first, track->interleaved.second, trackIndex);
        }
        else if (key == "server_port" || key == "port")
        {
            if (!track->ioDevice->updateRemotePorts(part1.toUShort(),
                part2.isEmpty() ? part1.toUShort() + 1 : part2.toUShort()))
            {
                return false;
            }
        }
        else if (key == "destination")
        {
            track->sdpMedia.connectionAddress = QHostAddress(value);
        }
    }
    return true;
}

void QnRtspClient::addAdditionAttrs( nx::network::http::Request* const request )
{
    for (QMap<QByteArray, QByteArray>::const_iterator i = m_additionAttrs.begin(); i != m_additionAttrs.end(); ++i)
        nx::network::http::insertOrReplaceHeader(
            &request->headers,
            nx::network::http::HttpHeader(i.key(), i.value()));
}

bool QnRtspClient::sendSetParameter(const QByteArray& paramName, const QByteArray& paramValue)
{
    NX_VERBOSE(this, "Sending SetParameter %1: %2", paramName, paramValue);
    nx::network::http::Request request;

    request.messageBody.append(paramName);
    request.messageBody.append(": ");
    request.messageBody.append(paramValue);
    request.messageBody.append("\r\n");

    request.requestLine.method = kSetParameterCommand;
    request.requestLine.url = requestUrl();
    request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(request.headers);
    request.headers.insert( nx::network::http::HttpHeader( "Session", m_SessionId.toLatin1() ) );
    request.headers.insert( nx::network::http::HttpHeader( "Content-Length", nx::utils::to_string(request.messageBody.size()) ) );
    return sendRequestInternal(std::move(request));
}

void QnRtspClient::addRangeHeader( nx::network::http::Request* const request, qint64 startPos, qint64 endPos )
{
    if (startPos != qint64(AV_NOPTS_VALUE))
    {
        nx::network::rtsp::header::Range range;

        range.type =
            [&]()
            {
                if (m_additionAttrs.contains(Qn::EC2_INTERNAL_RTP_FORMAT))
                    return nx::network::rtsp::header::Range::Type::nxClock;

                if (m_dateTimeFormat == DateTimeFormat::ISO)
                {
                    // For archive requests, explicitly use 'clock' regardless of the advertised
                    // range type, since there is no straightforward way to convert a UTC timestamp
                    // to NPT.
                    return nx::network::rtsp::header::Range::Type::clock;
                }

                if (nx::utils::startsWith(m_sdp.range, "npt=", nx::utils::CaseSensitivity::off))
                    return nx::network::rtsp::header::Range::Type::npt;
                else if (nx::utils::startsWith(m_sdp.range, "clock=", nx::utils::CaseSensitivity::off))
                    return nx::network::rtsp::header::Range::Type::clock;

                if (startPos == DATETIME_NOW)
                {
                    // Use npt for Live if no range header from server.
                    return nx::network::rtsp::header::Range::Type::npt;
                }

                return nx::network::rtsp::header::Range::Type::clock;
            }();

        range.startUs = startPos;

        if (endPos != qint64(AV_NOPTS_VALUE))
            range.endUs = endPos;

        nx::network::http::insertOrReplaceHeader(
            &request->headers,
            nx::network::http::HttpHeader("Range", range.serialize()));
    }
}

std::string QnRtspClient::getGuid()
{
    // client guid. used in proprietary extension.
    static std::string s_guid(nx::Uuid::createUuid().toSimpleStdString());
    return s_guid;
}

nx::network::http::Request QnRtspClient::createPlayRequest( qint64 startPos, qint64 endPos )
{
    nx::network::http::Request request;
    request.requestLine.method = kPlayCommand;

    bool hasSrtpTrack = false;
    for (const auto& track: m_sdpTracks)
    {
        if (isSecureProfile(track.sdpMedia.protocol))
        {
            hasSrtpTrack = true;
            break;
        }
    }

    const nx::Url sessionControlUrl(m_sdp.controlUrl);
    request.requestLine.url =
        hasSrtpTrack && m_sdp.controlUrl != "*" && sessionControlUrl.isValid()
        ? sessionControlUrl
        : nx::Url(m_contentBase);
    request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(request.headers);
    request.headers.insert( nx::network::http::HttpHeader( "Session", m_SessionId.toLatin1() ) );
    addRangeHeader( &request, startPos, endPos );
    addAdditionalHeaders(kPlayCommand, &request.headers);
    request.headers.insert( nx::network::http::HttpHeader( "Scale", QByteArray::number(m_scale)) );
    if (m_playNowMode)
    {
        nx::network::http::insertOrReplaceHeader(
            &request.headers,
            nx::network::http::HttpHeader("x-play-now", "true"));
        nx::network::http::insertOrReplaceHeader(
            &request.headers,
            nx::network::http::HttpHeader(Qn::GUID_HEADER_NAME, getGuid()));
    }
    return request;
}

bool QnRtspClient::sendPlay(qint64 startPos, qint64 endPos, double scale)
{
    QByteArray response;

    m_scale = scale;

    nx::network::http::Request request = createPlayRequest( startPos, endPos );
    if( !sendRequestAndReceiveResponse( std::move(request), response ) )
    {
        if (!m_SessionId.isEmpty())
            sendTeardown();
        stop();
        return false;
    }

    while (1)
    {
        QString cseq = extractRtspParam(QLatin1String(response), QLatin1String("CSeq:"));
        if (cseq.toInt() == (int)m_csec-1)
            break;
        else if (!readTextResponse(response))
            return false; // try next response
    }

    QString tmp = extractRtspParam(QLatin1String(response), QLatin1String("Range:"));
    if (!tmp.isEmpty())
        parseRangeHeader(tmp);

    tmp = extractRtspParam(QLatin1String(response), QLatin1String("x-video-layout:"));
    if (!tmp.isEmpty())
        m_videoLayout = tmp; // refactor here: add all attributes to list

    if (response.startsWith("RTSP/1.0 200"))
    {
        updateTransportHeader(response);
        m_keepAliveTime.restart();
        return true;
    }

    return false;
}

bool QnRtspClient::sendPause()
{
    nx::network::http::Request request;
    request.requestLine.method = kPauseCommand;
    request.requestLine.url = requestUrl();
    request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(request.headers);
    request.headers.insert( nx::network::http::HttpHeader( "Session", m_SessionId.toLatin1() ) );
    return sendRequestInternal(std::move(request));
}

bool QnRtspClient::sendTeardown()
{
    nx::network::http::Request request;
    request.requestLine.method = kTeardownCommand;
    request.requestLine.url = requestUrl();
    request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(request.headers);
    request.headers.insert( nx::network::http::HttpHeader( "Session", m_SessionId.toLatin1() ) );
    return sendRequestInternal(std::move(request));
}

void QnRtspClient::sendKeepAliveIfNeeded()
{
    if (m_config.disableKeepAlive || !m_keepAliveSupported)
        return;

    if (milliseconds(m_keepAliveTime.elapsed()) < m_keepAliveTimeOut * kKeepAliveGuardInterval)
        return;

    if (!sendKeepAlive())
        NX_WARNING(this, "Failed to send keep alive message");

    m_keepAliveTime.restart();
}

bool QnRtspClient::sendKeepAlive()
{
    NX_DEBUG(this, "Send keep alive message, keepAliveTimeOut: %1, url: %2",
        m_keepAliveTimeOut, m_url);
    nx::network::http::Request request;
    request.requestLine.method = kGetParameterCommand;
    request.requestLine.url = requestUrl();
    request.requestLine.version = nx::network::rtsp::rtsp_1_0;
    addCommonHeaders(request.headers);
    request.headers.insert( nx::network::http::HttpHeader( "Session", m_SessionId.toLatin1() ) );
    return sendRequestInternal(std::move(request));
}

void QnRtspClient::sendBinaryResponse(const quint8* buffer, int size)
{
    if (!m_tcpSock)
        return;

    if (size > int(sizeof(FrameHeader)) && buffer[0] == '$')
    {
        const int channelNumber = buffer[1];
        if (auto srtpEncryptor = srtpEncryptorForChannel(channelNumber))
        {
            nx::utils::ByteArray encrypted;
            encrypted.write(reinterpret_cast<const char*>(buffer), size);

            if (!srtpEncryptor->encryptPacket(&encrypted, sizeof(FrameHeader)))
            {
                NX_WARNING(this,
                    "Failed to encrypt outgoing RTSP interleaved packet on channel %1",
                    channelNumber);
                return;
            }

            const int encryptedPayloadSize = encrypted.size() - sizeof(FrameHeader);
            auto data = reinterpret_cast<quint8*>(encrypted.data());
            data[2] = quint8((encryptedPayloadSize >> 8) & 0xff);
            data[3] = quint8(encryptedPayloadSize & 0xff);

            NX_VERBOSE(this,
                "Send encrypted RTSP packet channel=%1 size=%2",
                channelNumber,
                encrypted.size());
            m_tcpSock->send(encrypted.constData(), encrypted.size());
            return;
        }
    }

    m_tcpSock->send(buffer, size);
}

void QnRtspClient::processTextData(const QByteArray& textData)
{
    const int requestLineLen = textData.indexOf("\r\n");
    if (requestLineLen == -1)
    {
        NX_VERBOSE(this, "Drop data, size: '%1'", textData.size());
        return;
    }

    NX_VERBOSE(this, "Process text message: '%1'", textData);
    nx::network::http::RequestLine requestLine;
    requestLine.parse(std::string_view(textData.data(), requestLineLen));

    if (requestLine.method == "SET_PARAMETER")
    {
        nx::network::http::Response response;
        response.statusLine.version = nx::network::rtsp::rtsp_1_0;
        response.statusLine.statusCode = nx::network::http::StatusCode::Value::ok;
        response.statusLine.reasonPhrase = "OK";

        response.headers.insert({"User-Agent", m_userAgent});

        nx::network::http::Request request;
        request.parse(std::string_view(textData.data(), textData.size()));
        for (const auto& header: request.headers)
        {
            const QString lowerName = QString::fromStdString(header.first).toLower();
            if (lowerName == "cseq" || lowerName == "session")
                response.headers.insert(header);
        }

        nx::Buffer buffer;
        response.serialize(&buffer);
        if (m_tcpSock->send(buffer.data(), buffer.size()) <= 0)
            NX_DEBUG(this, "Failed to send response: %1", SystemError::getLastOSErrorText());

        return;
    }

    const QString range = extractRtspParam(textData, "Range:");
    if (!range.isEmpty())
        parseRangeHeader(range);
}

bool QnRtspClient::readAndProcessTextData()
{
    // have text response or part of text response.
    if (!m_tcpSock)
        return false;

    if (m_responseBufferLen >= kResponseBufferLength)
    {
        NX_DEBUG(this, "Failed to read text interleaved packet(buffer overflow), buffer size: %1",
            m_responseBufferLen);
        // NOTE: #skolesnik. The buffer contains data that never became a complete RTSP text
        // message and does not align to a valid '$' interleaved frame. nextRtspMessage() keeps
        // reporting "need more data", so nothing is consumed and retrying would hit the same full
        // buffer again. Drop the unrecoverable buffered bytes and keep the current socket open so
        // the next read can process subsequent input from the stream.
        m_responseBufferLen = 0;
        return false;
    }

    const int bytesRead = readSocketWithBuffering(m_responseBuffer + m_responseBufferLen,
        /*bufSize*/ std::min<int>(1024, kResponseBufferLength - m_responseBufferLen),
        /*readSome*/ true);
    if (bytesRead <= 0)
    {
        NX_DEBUG(this, "Failed to read text interleaved packet, length: %1", m_responseBufferLen);
        return false;
    }
    m_responseBufferLen += bytesRead;

    int maxChannelNumber = m_rtpToTrack.size() - 1;
    while (true)
    {
        const auto messageSize = nextRtspMessage(
            m_responseBuffer, m_responseBufferLen, maxChannelNumber);

        if (messageSize <= 0)
            return true;

        processTextData(QByteArray::fromRawData((const char*) m_responseBuffer, messageSize));
        memmove(m_responseBuffer, m_responseBuffer + messageSize, m_responseBufferLen - messageSize);
        m_responseBufferLen -= messageSize;
    };
    return true;
}

int QnRtspClient::readBinaryResponse(quint8* data, int maxDataSize)
{
    constexpr int frameHeaderSize = sizeof(FrameHeader);

    if (!m_tcpSock)
        return 0;

    while (true)
    {
        while (m_tcpSock->isConnected())
        {
            while (m_responseBufferLen < frameHeaderSize)
            {
                const int bytesRead =
                    readSocketWithBuffering(m_responseBuffer + m_responseBufferLen,
                        /*bufSize*/ frameHeaderSize - m_responseBufferLen,
                        /*readSome*/ true);
                if (bytesRead <= 0)
                    return bytesRead;
                m_responseBufferLen += bytesRead;
            }
            if (m_responseBuffer[0] == '$')
                break;

            // have text response or part of text response.
            if (!readAndProcessTextData())
                return -1;
        }

        if (m_responseBufferLen < frameHeaderSize || '$' != m_responseBuffer[0])
            return 0;

        const int dataLen = (m_responseBuffer[2] << 8) + m_responseBuffer[3] + frameHeaderSize;
        const int channelNumber = m_responseBuffer[1];
        if (maxDataSize < dataLen)
            return -2; // not enough buffer
        quint8* const packetStart = data;
        quint8* writePtr = packetStart;
        const int copyLen = std::min<int>(dataLen, m_responseBufferLen);
        memcpy(writePtr, m_responseBuffer, copyLen);
        if (m_responseBufferLen > copyLen)
            memmove(m_responseBuffer, m_responseBuffer + copyLen, m_responseBufferLen - copyLen);
        writePtr += copyLen;
        m_responseBufferLen -= copyLen;
        for (int dataRestLen = dataLen - copyLen; dataRestLen > 0;)
        {
            const int bytesRead = readSocketWithBuffering(writePtr, dataRestLen, true);
            if (bytesRead <= 0)
                return bytesRead;
            dataRestLen -= bytesRead;
            writePtr += bytesRead;
        }

        int decryptedLen = dataLen;
        const auto decryptResult = decryptPacketIfNeeded(
            srtpDecryptorForChannel(channelNumber).get(), packetStart, &decryptedLen);
        if (decryptResult == nx::rtsp::SrtpDecryptor::Result::packetRejected)
        {
            NX_VERBOSE(this, "Discard rejected SRTP TCP packet on channel %1", channelNumber);
            continue;
        }
        if (decryptResult != nx::rtsp::SrtpDecryptor::Result::success)
            return -1;

        return decryptedLen;
    }
}

quint8* QnRtspClient::prepareDemuxedData(std::vector<nx::utils::ByteArray*>& demuxedData, int channel, int reserve)
{
    if (channel >= 0 && demuxedData.size() <= (size_t)channel)
        demuxedData.resize(channel+1, nullptr);
    if (demuxedData[channel] == 0)
        demuxedData[channel] = new nx::utils::ByteArray(
            /*capacity*/ 32, /*alignment*/ 16, AV_INPUT_BUFFER_PADDING_SIZE);
    nx::utils::ByteArray* dataVect = demuxedData[channel];
    //dataVect->resize(dataVect->size() + reserve);
    dataVect->reserve(dataVect->size() + reserve);
    return (quint8*) dataVect->data() + dataVect->size();
}

int QnRtspClient::readBinaryResponse(std::vector<nx::utils::ByteArray*>& demuxedData, int& channelNumber)
{
    constexpr int frameHeaderSize = sizeof(FrameHeader);

    if (!m_tcpSock)
        return 0;

    while (true)
    {
        while (m_tcpSock->isConnected())
        {
            while (m_responseBufferLen < frameHeaderSize)
            {
                const int bytesRead =
                    readSocketWithBuffering(m_responseBuffer + m_responseBufferLen,
                        /*bufSize*/ frameHeaderSize - m_responseBufferLen,
                        /*readSome*/ true);
                if (bytesRead <= 0)
                    return bytesRead;
                m_responseBufferLen += bytesRead;
            }
            if (m_responseBuffer[0] == '$')
                break;

            if (!readAndProcessTextData())
            {
                NX_DEBUG(this, "Failed to process text message");
                return -1;
            }
        }

        if (m_responseBufferLen < frameHeaderSize || '$' != m_responseBuffer[0])
            return 0;

        const int dataLen = (m_responseBuffer[2] << 8) + m_responseBuffer[3] + frameHeaderSize;
        const int copyLen = qMin(dataLen, m_responseBufferLen);
        channelNumber = m_responseBuffer[1];
        const int initialSize =
            demuxedData.size() > (size_t) channelNumber && demuxedData[channelNumber]
            ? demuxedData[channelNumber]->size()
            : 0;
        quint8* const packetStart = prepareDemuxedData(demuxedData, channelNumber, dataLen);
        quint8* writePtr = packetStart;

        memcpy(writePtr, m_responseBuffer, copyLen);
        if (m_responseBufferLen > copyLen)
            memmove(m_responseBuffer, m_responseBuffer + copyLen, m_responseBufferLen - copyLen);
        writePtr += copyLen;
        m_responseBufferLen -= copyLen;

        for (int dataRestLen = dataLen - copyLen; dataRestLen > 0;)
        {
            const int bytesRead = readSocketWithBuffering(writePtr, dataRestLen, true);
            if (bytesRead <= 0)
                return bytesRead;

            dataRestLen -= bytesRead;
            writePtr += bytesRead;
        }

        demuxedData[channelNumber]->finishWriting(dataLen);
        int decryptedLen = dataLen;
        const auto decryptResult = decryptPacketIfNeeded(
            srtpDecryptorForChannel(channelNumber).get(), packetStart, &decryptedLen);
        if (decryptResult == nx::rtsp::SrtpDecryptor::Result::packetRejected)
        {
            NX_VERBOSE(this, "Discard rejected SRTP TCP packet on channel %1", channelNumber);
            demuxedData[channelNumber]->resize(initialSize);
            continue;
        }
        if (decryptResult != nx::rtsp::SrtpDecryptor::Result::success)
        {
            demuxedData[channelNumber]->resize(initialSize);
            return -1;
        }

        demuxedData[channelNumber]->resize(initialSize + decryptedLen);
        return decryptedLen;
    }
}

std::shared_ptr<nx::rtsp::SrtpEncryptor> QnRtspClient::srtpEncryptorForChannel(
    int channelNumber) const
{
    if (channelNumber < 0 || channelNumber >= (int) m_rtpToTrack.size())
        return nullptr;

    const auto& channel = m_rtpToTrack[channelNumber];
    if (channel.trackIndex < 0 || channel.trackIndex >= (int) m_sdpTracks.size())
        return nullptr;

    return m_sdpTracks[channel.trackIndex].srtpEncryptor;
}

std::shared_ptr<nx::rtsp::SrtpDecryptor> QnRtspClient::srtpDecryptorForChannel(
    int channelNumber) const
{
    if (channelNumber < 0 || channelNumber >= (int) m_rtpToTrack.size())
        return nullptr;

    const auto& channel = m_rtpToTrack[channelNumber];
    if (channel.trackIndex < 0 || channel.trackIndex >= (int) m_sdpTracks.size())
        return nullptr;

    return m_sdpTracks[channel.trackIndex].srtpDecryptor;
}

nx::rtsp::SrtpDecryptor::Result QnRtspClient::decryptPacketIfNeeded(
    nx::rtsp::SrtpDecryptor* srtpDecryptor, quint8* data, int* inOutSize)
{
    constexpr int frameHeaderSize = sizeof(FrameHeader);

    if (!data || !inOutSize || *inOutSize < frameHeaderSize || data[0] != '$') //< Non-binary data.
        return nx::rtsp::SrtpDecryptor::Result::error;

    if (!srtpDecryptor)
        return nx::rtsp::SrtpDecryptor::Result::success;

    int payloadSize = *inOutSize - frameHeaderSize;
    if (payloadSize <= 0)
        return nx::rtsp::SrtpDecryptor::Result::error;

    const auto result = srtpDecryptor->decryptPacket(data + frameHeaderSize, &payloadSize);
    if (result != nx::rtsp::SrtpDecryptor::Result::success)
        return result;

    *inOutSize = payloadSize + frameHeaderSize;
    data[2] = quint8((payloadSize >> 8) & 0xff);
    data[3] = quint8(payloadSize & 0xff);
    return nx::rtsp::SrtpDecryptor::Result::success;
}

bool QnRtspClient::processTcpRtcpData(const quint8* data, int size)
{
    if (size < 4 || data[0] != '$')
        return false;
    int rtpChannelNum = data[1];
    int trackNum = getTrackNum(rtpChannelNum);
    if (trackNum >= (int)m_sdpTracks.size())
        return false;
    QnRtspIoDevice* ioDevice = m_sdpTracks[trackNum].ioDevice.get();
    if (!ioDevice)
        return false;

    nx::rtp::RtcpSenderReport senderReport;
    if (senderReport.read(data + 4, size - 4))
    {
        if (ioDevice->getSSRC() == 0 || ioDevice->getSSRC() == senderReport.ssrc)
            ioDevice->setSenderReport(senderReport);
    }
    return true;
}

// demux text data only
bool QnRtspClient::readTextResponse(QByteArray& response)
{
    if (!m_tcpSock)
        return false;
    int ignoreDataSize = 0;
    bool needMoreData = m_responseBufferLen == 0;
    for (int i = 0; i < 1000 && ignoreDataSize < 1024*1024*3 && m_tcpSock->isConnected(); ++i)
    {
        if (needMoreData) {
            int bytesRead = readSocketWithBuffering(m_responseBuffer + m_responseBufferLen, qMin(1024, kResponseBufferLength - m_responseBufferLen), true);
            if (bytesRead <= 0)
            {
                if( bytesRead == 0 )
                {
                    NX_DEBUG(this, "RTSP connection to %1 has been unexpectedly closed",
                        m_tcpSock->getForeignAddress());
                }
                else if (!m_tcpSock->isClosed())
                {
                    NX_DEBUG(this, "Error reading RTSP response from %1. %2",
                        m_tcpSock->getForeignAddress(), SystemError::getLastOSErrorText());
                }
                return false; //< error occurred or connection closed
            }
            m_responseBufferLen += bytesRead;
        }
        if (m_responseBuffer[0] == '$') {
            // binary data
            quint8 tmpData[kResponseBufferLength];
            int bytesRead = readBinaryResponse(tmpData, sizeof(tmpData)); // skip binary data
            if (bytesRead < 0)
            {
                NX_DEBUG(this, "Failed to read data from socket: %1",
                    m_tcpSock->getForeignAddress());
                return false;
            }

            int rtpChannelNum = tmpData[1];
            if (isRtcp(rtpChannelNum))
            {
                if (!processTcpRtcpData(tmpData, bytesRead))
                    NX_VERBOSE(this, "Can't parse RTCP report while reading text response");
            }

            int oldIgnoreDataSize = ignoreDataSize;
            ignoreDataSize += bytesRead;
            if (oldIgnoreDataSize / 64000 != ignoreDataSize/64000)
                QnSleep::msleep(1);
            needMoreData = m_responseBufferLen == 0;
        }
        else
        {
            // text data
            int msgLen = QnTCPConnectionProcessor::isFullMessage(QByteArray::fromRawData((const char*)m_responseBuffer, m_responseBufferLen));
            if (msgLen < 0)
                return false;

            if (msgLen > 0)
            {
                response = QByteArray((const char*) m_responseBuffer, msgLen);
                memmove(m_responseBuffer, m_responseBuffer + msgLen, m_responseBufferLen - msgLen);
                m_responseBufferLen -= msgLen;
                return true;
            }
            needMoreData = true;
        }
        if (m_responseBufferLen == kResponseBufferLength)
        {
            NX_DEBUG(this, "RTSP response from %1 has exceeded max response size (%2)",
                m_tcpSock->getForeignAddress(), kResponseBufferLength);
            return false;
        }
    }
    return false;
}

QString extractRtspParam(const QString& buffer, const QString& paramName)
{
    int begin = buffer.indexOf(paramName, 0, Qt::CaseInsensitive);
    if (begin == -1)
        return "";

    begin += paramName.size();

    const int end = buffer.indexOf("\r\n", begin);
    if (end == -1)
        return "";

    return buffer.mid(begin, end - begin).trimmed();
}

void QnRtspClient::updateTransportHeader(QByteArray& response)
{
    QString tmp = extractRtspParam(QLatin1String(response), QLatin1String("Transport:"));
    if (tmp.size() > 0)
    {
        QStringList tmpList = tmp.split(QLatin1Char(';'));
        for (int i = 0; i < tmpList.size(); ++i)
        {
            if (tmpList[i].startsWith(QLatin1String("port")))
            {
                QStringList tmpParams = tmpList[i].split(QLatin1Char('='));
                if (tmpParams.size() > 1)
                    m_ServerPort = tmpParams[1].toInt();
            }
        }
    }
}

void QnRtspClient::setTransport(nx::vms::api::RtpTransportType transport)
{
    m_transport = transport;
}

void QnRtspClient::setAdditionalSupportedCodecs(std::set<QString> additionalSupportedCodecs)
{
    m_additionalSupportedCodecs = std::move(additionalSupportedCodecs);
}

QString QnRtspClient::getTrackCodec(int rtpChannelNum)
{
    if (rtpChannelNum < (int)m_rtpToTrack.size())
        return m_sdpTracks[m_rtpToTrack[rtpChannelNum].trackIndex].sdpMedia.rtpmap.codecName;

    return QString();
}

bool QnRtspClient::isRtcp(int rtpChannelNum)
{
    if (rtpChannelNum < (int)m_rtpToTrack.size())
        return m_rtpToTrack[rtpChannelNum].isRtcp;
    return false;
}

int QnRtspClient::getTrackNum(int rtpChannelNum)
{
    if (rtpChannelNum < (int)m_rtpToTrack.size())
        return m_rtpToTrack[rtpChannelNum].trackIndex;
    return 0;
}

qint64 QnRtspClient::startTime() const
{
    return m_startTime;
}

qint64 QnRtspClient::endTime() const
{
    return m_endTime;
}

float QnRtspClient::getScale() const
{
    return m_scale;
}

void QnRtspClient::setScale(float value)
{
    m_scale = value;
}

void QnRtspClient::setAdditionAttribute(const QByteArray& name, const QByteArray& value)
{
    m_additionAttrs.insert(name, value);
}

void QnRtspClient::removeAdditionAttribute(const QByteArray& name)
{
    m_additionAttrs.remove(name);
}

void QnRtspClient::setTCPTimeout(std::chrono::milliseconds timeout)
{
    m_tcpTimeout = timeout;
    NX_MUTEX_LOCKER lock(&m_socketMutex);
    if (m_tcpSock)
    {
        m_tcpSock->setRecvTimeout(m_tcpTimeout);
        m_tcpSock->setSendTimeout(m_tcpTimeout);
    }
}

void QnRtspClient::setTcpRecvBufferSize(int value)
{
    m_tcpRecvBufferSize = value;
    NX_MUTEX_LOCKER lock(&m_socketMutex);
    if (m_tcpRecvBufferSize && m_tcpSock)
        m_tcpSock->setRecvBufferSize(m_tcpRecvBufferSize);
}

std::chrono::milliseconds QnRtspClient::getTCPTimeout() const
{
    return m_tcpTimeout;
}

void QnRtspClient::setUsernameAndPassword(
    const QString& username,
    const QString& password,
    nx::network::http::header::AuthScheme::Value defaultAuthScheme)
{
    setCredentials(
        nx::network::http::Credentials(
            username.toStdString(),
            nx::network::http::PasswordAuthToken(password.toStdString())),
        defaultAuthScheme);
}

void QnRtspClient::setCredentials(const nx::network::http::Credentials& credentials,
    nx::network::http::header::AuthScheme::Value defaultAuthScheme)
{
    using namespace nx::network::http;
    m_credentials = credentials;
    switch (credentials.authToken.type)
    {
        case nx::network::http::AuthTokenType::none:
            m_defaultAuthScheme = nx::network::http::header::AuthScheme::none;
            return;
        case nx::network::http::AuthTokenType::password:
            NX_ASSERT(defaultAuthScheme == header::AuthScheme::basic
                || defaultAuthScheme == header::AuthScheme::digest);
            m_defaultAuthScheme = defaultAuthScheme;
            return;
        case nx::network::http::AuthTokenType::ha1:
            m_defaultAuthScheme = nx::network::http::header::AuthScheme::digest;
            return;
        case nx::network::http::AuthTokenType::bearer:
            m_defaultAuthScheme = nx::network::http::header::AuthScheme::bearer;
            return;
    }
    NX_ASSERT(false, NX_FMT("Unknown AuthTokenType %1", (int) credentials.authToken.type));
}

const nx::network::http::Credentials& QnRtspClient::getCredentials() const
{
    return m_credentials;
}

nx::Url QnRtspClient::getUrl() const
{
    return m_url;
}

void QnRtspClient::setMediaTypeEnabled(nx::rtp::Sdp::MediaType mediaType, bool enabled)
{
    if (enabled)
        m_disabledMediaTypes.erase(mediaType);
    else
        m_disabledMediaTypes.insert(mediaType);
}

bool QnRtspClient::isMediaTypeEnabled(nx::rtp::Sdp::MediaType mediaType) const
{
    return !m_disabledMediaTypes.contains(mediaType);
}

void QnRtspClient::setProxyAddr(const nx::String& addr, int port)
{
    m_proxyAddress = nx::network::SocketAddress(addr, (uint16_t) port);
}

void QnRtspClient::setProxySocket(std::unique_ptr<nx::network::AbstractStreamSocket> proxySocket)
{
    m_proxySocket = std::move(proxySocket);
}

void QnRtspClient::resetProxyAddr()
{
    m_proxyAddress.reset();
    m_proxySocket.reset();
}

void QnRtspClient::setPlayNowModeAllowed(bool value)
{
    m_playNowMode = value;
}

bool QnRtspClient::isPlayNowMode() const
{
    return m_playNowMode;
}

void QnRtspClient::setUserAgent(const QString& value)
{
    m_userAgent = value.toUtf8();
}

QString QnRtspClient::getVideoLayout() const
{
    return m_videoLayout;
}

#if defined(Q_OS_LINUX)
void sleepIfEmptySocket(nx::network::AbstractStreamSocket* socket)
{
    static const size_t ADDITIONAL_READ_BUFFER_CAPACITY = 64 * 1024;
    static const size_t MS_PER_SEC = 1000;
    static const size_t MAX_BITRATE_BITS_PER_SECOND = 50*1024*1024;
    static const size_t MAX_BITRATE_BYTES_PER_SECOND = MAX_BITRATE_BITS_PER_SECOND / CHAR_BIT;
    static_assert(
        MAX_BITRATE_BYTES_PER_SECOND > ADDITIONAL_READ_BUFFER_CAPACITY * 10,
        "MAX_BITRATE_BYTES_PER_SECOND MUST be 10 times greater than ADDITIONAL_READ_BUFFER_CAPACITY");

    //TODO #akolesnikov Better to find other solution and remove this code.
    //At least, move ioctl call to sockets, since socket->handle() is deprecated method
    //(with nat traversal introduced, not every socket will have handle)
    int bytesAv = 0;
    if ((ioctl(socket->handle(), FIONREAD, &bytesAv) == 0) && //socket read buffer size is unknown to us
        bytesAv == 0)    //socket read buffer is empty
    {
        //This sleep somehow reduces CPU time spent by process in kernel space on arm platform
        //Possibly, it is workaround of some other bug somewhere else
        //This code works only on Raspberry and NX1
        QThread::msleep(MS_PER_SEC / (MAX_BITRATE_BYTES_PER_SECOND / ADDITIONAL_READ_BUFFER_CAPACITY));
    }
}
#endif // defined(Q_OS_LINUX)

int QnRtspClient::readSocketWithBuffering(quint8* buf, size_t bufSize, bool readSome)
{
    #if defined(Q_OS_LINUX)
        if (m_config.sleepIfEmptySocket)
            sleepIfEmptySocket(m_tcpSock.get());
    #endif

    int bytesRead = m_tcpSock->recv(buf, (unsigned int) bufSize, readSome ? 0 : MSG_WAITALL);
    if (bytesRead > 0)
        m_lastReceivedDataTimer.restart();
    else
        NX_DEBUG(this, "Failed to read data from socket, bytesRead: %1", bytesRead);

    return bytesRead;
}

CameraDiagnostics::Result QnRtspClient::parseErrorResponse(
    const nx::network::rtsp::RtspResponse& response)
{
    std::string allowValue = nx::network::http::getHeaderValue(response.headers, "Allow");
    std::transform(allowValue.begin(), allowValue.end(), allowValue.begin(), ::toupper);
    if (!allowValue.empty()
         && allowValue.find("GET") != std::string::npos
         && allowValue.find("HEAD") != std::string::npos)
    {
        return CameraDiagnostics::UnsupportedProtocolResult(
            m_url.toString(), nx::network::http::kUrlSchemeName);
    }

    return CameraDiagnostics::RequestFailedResult(
        m_url.toString(), nx::String(response.statusLine.reasonPhrase));
}

CameraDiagnostics::Result QnRtspClient::sendRequestAndReceiveResponse(
    nx::network::http::Request&& request, QByteArray& responseBuf)
{
    nx::network::rtsp::StatusCodeValue prevStatusCode = nx::network::http::StatusCode::ok;

    if (request.requestLine.method != kOptionsCommand)
        addAdditionAttrs(&request);

    NX_VERBOSE(this, "Send: %1", request.requestLine.toString());
    const auto defaultPort =
        nx::network::url::getDefaultPortForScheme(m_url.scheme().toStdString());
    const int port = m_url.port(defaultPort.value_or(nx::network::rtsp::DEFAULT_RTSP_PORT));

    if (!m_tcpSock)
        return CameraDiagnostics::ConnectionClosedUnexpectedlyResult(m_url.host(), port);

    for (int i = 0; i < 3; ++i) //< Avoid infinite loop in case of incorrect server behavior.
    {
        fillRequestAuthorization(&request);

        nx::Buffer requestBuf;
        request.serialize( &requestBuf );
        if( m_tcpSock->send(requestBuf.data(), requestBuf.size()) <= 0 )
        {
            NX_DEBUG(this, "Failed to send request: %1", SystemError::getLastOSErrorText());
            return CameraDiagnostics::ConnectionClosedUnexpectedlyResult(m_url.host(), port);
        }

        if( !readTextResponse(responseBuf) )
        {
            NX_DEBUG(this, "Failed to read response");
            return CameraDiagnostics::ConnectionClosedUnexpectedlyResult(m_url.host(), port);
        }

        // Workaround for some buggy cameras that send '\r\n' after SDP in addition to content-length.
        if (responseBuf.startsWith("\r\n") && request.requestLine.method == kSetupCommand)
            responseBuf.remove(0, 2);

        nx::network::rtsp::RtspResponse response;
        if (!response.parse(nx::ConstBufferRefType(responseBuf.data(), responseBuf.size())))
        {
            NX_DEBUG(this, "Failed to parse response: '%1', method %2",
                responseBuf, request.requestLine.method);
            return CameraDiagnostics::ConnectionClosedUnexpectedlyResult(m_url.host(), port);
        }

        m_serverInfo = nx::network::http::getHeaderValue(
            response.headers, nx::network::http::header::Server::NAME);

        NX_VERBOSE(this, "Got response. url='%1', response= %2",
            request.requestLine.url, responseBuf);

        switch (response.statusLine.statusCode)
        {
            case nx::network::http::StatusCode::ok:
                return CameraDiagnostics::NoErrorResult();

            case nx::network::http::StatusCode::unauthorized:
            case nx::network::http::StatusCode::proxyAuthenticationRequired:
                if (m_credentials.authToken.isBearerToken())
                {
                    NX_DEBUG(this, "Bearer authentication failed");
                    return CameraDiagnostics::NotAuthorisedResult(m_url);
                }

                if (prevStatusCode == response.statusLine.statusCode)
                {
                    NX_DEBUG(this, "Already tried authentication and have been rejected");
                    return CameraDiagnostics::NotAuthorisedResult(m_url);
                }

                prevStatusCode = response.statusLine.statusCode;
                break;

            default:
                NX_DEBUG(this, "Response failed: %1", response.statusLine.toString());
                return parseErrorResponse(response);
        }

        addCommonHeaders(request.headers); //< Update sequence after unauthorized response.

        m_isProxyAuthorizationRequired =
            response.statusLine.statusCode == nx::network::http::StatusCode::proxyAuthenticationRequired;
        const auto authenticateHeaderName =
            m_isProxyAuthorizationRequired ? "Proxy-Authenticate" : "WWW-Authenticate";
        m_responseAuthenticate.reset();
        const auto range = response.headers.equal_range(authenticateHeaderName);
        for (auto it = range.first; it != range.second; ++it)
        {
            nx::network::http::header::WWWAuthenticate authenticate;
            if (!authenticate.parse(it->second))
            {
                NX_DEBUG(this,
                    "Authentication to %1 failed with wrong %2 header value \"%3\" in response.",
                    m_url, authenticateHeaderName, it->second);
                continue;
            }
            if (m_ignoreQopInDigest)
                authenticate.params.erase("qop");
            if (authenticate.authScheme == nx::network::http::header::AuthScheme::digest)
            {
                const auto algorithmIt = authenticate.params.find("algorithm");
                const auto algorithm = algorithmIt != authenticate.params.end()
                    ? algorithmIt->second : std::string();
                if (!nx::network::http::isDigestAlgorithmSupported(algorithm))
                {
                    NX_DEBUG(this, "Skipping unsupported digest algorithm \"%1\" from %2",
                        algorithm, m_url);
                    continue;
                }
            }
            m_responseAuthenticate = std::move(authenticate);
            break;
        }
    }

    NX_VERBOSE(this, "Response after last retry: %1", prevStatusCode);
    return CameraDiagnostics::ConnectionClosedUnexpectedlyResult(m_url.host(), port);
}

QByteArray QnRtspClient::serverInfo() const
{
    return m_serverInfo;
}

const std::vector<QnRtspClient::SDPTrackInfo>& QnRtspClient::getTrackInfo() const
{
    return m_sdpTracks;
}

void QnRtspClient::setUnencryptedMediaPolicy(UnencryptedMediaPolicy value)
{
    m_unencryptedMediaPolicy = value;
}

bool QnRtspClient::isEncrypted(const SDPTrackInfo& track,
    nx::vms::api::RtpTransportType transport,
    bool isDirectTlsConnection)
{
    return track.srtpDecryptor
        || (isDirectTlsConnection && transport == nx::vms::api::RtpTransportType::tcp);
}

bool QnRtspClient::isMediaEncrypted() const
{
    if (!m_actualTransport || !nx::vms::api::streaming_protocol::isSecureUrl(m_url))
        return false;

    return std::ranges::all_of(m_sdpTracks,
        [this](const SDPTrackInfo& track)
        {
            return !track.setupSuccess
                || isEncrypted(track, *m_actualTransport, m_isDirectTlsConnection);
        });
}

nx::network::AbstractStreamSocket* QnRtspClient::tcpSock()
{
    NX_MUTEX_LOCKER lock(&m_socketMutex);
    return m_tcpSock.get();
}

void QnRtspClient::setDateTimeFormat(const DateTimeFormat& format)
{
    m_dateTimeFormat = format;
}

void QnRtspClient::addRequestHeader(
    std::string_view requestName, const nx::network::http::HttpHeader& header)
{
    nx::network::http::insertOrReplaceHeader(&m_additionalHeaders[std::string(requestName)], header);
}

QElapsedTimer QnRtspClient::lastReceivedDataTimer() const
{
    return m_lastReceivedDataTimer;
}

void QnRtspClient::setCloudConnectEnabled(bool enabled)
{
    m_natTraversal = enabled
        ? nx::network::NatTraversalSupport::enabled
        : nx::network::NatTraversalSupport::disabled;
}

void QnRtspClient::setIgnoreQopInDigest(bool value)
{
    m_ignoreQopInDigest = value;
}

bool QnRtspClient::ignoreQopInDigest() const
{
    return m_ignoreQopInDigest;
}
void QnRtspClient::setDoSendOptions(bool value)
{
    m_doSendOptions = value;
}

void QnRtspClient::setConnectionTimeout(std::chrono::milliseconds timeout)
{
    m_tcpConnectionTimeout = timeout;
}

std::chrono::milliseconds QnRtspClient::connectionTimeout() const
{
    return m_tcpConnectionTimeout;
}
