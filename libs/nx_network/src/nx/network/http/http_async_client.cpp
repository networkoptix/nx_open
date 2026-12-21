// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "http_async_client.h"

#include <nx/network/buffered_stream_socket.h>
#include <nx/network/http/log/har.h>
#include <nx/network/nx_network_ini.h>
#include <nx/network/socket_factory.h>
#include <nx/network/socket_global.h>
#include <nx/network/url/url_builder.h>
#include <nx/network/url/url_parse_helper.h>
#include <nx/utils/crypt/linux_passwd_crypt.h>
#include <nx/utils/datetime.h>
#include <nx/utils/log/log.h>
#include <nx/utils/system_error.h>
#include <nx/utils/thread/mutex.h>

#include "auth_cache.h"
#include "auth_tools.h"
#include "custom_headers.h"
#include "http_client_message_body_source.h"
#include "nonce_cache.h"

namespace {

static bool forceTrafficLogging = false;

static bool logTraffic()
{
    return nx::network::ini().httpClientTraffic || forceTrafficLogging;
}

} // namespace

namespace nx::network::http {

//-------------------------------------------------------------------------------------------------

/**
 * A persistent connection is not reused if it has been idle for at least
 * (server Keep-Alive timeout - this margin): the request must reach the server before the
 * server closes the idle connection.
 */
static constexpr std::chrono::milliseconds kKeepAliveTimeoutSafetyMargin = std::chrono::seconds(1);

static ClientOptions::Timeouts kDefaultTimeouts{
    /*sendTimeout*/ std::chrono::milliseconds(10001),
    /*responseReadTimeout*/ std::chrono::milliseconds(10002),
    /*messageBodyReadTimeout*/ std::chrono::milliseconds(10003),
};

const ClientOptions::Timeouts& ClientOptions::Timeouts::defaults()
{
    return kDefaultTimeouts;
}

void ClientOptions::Timeouts::setDefaults(Timeouts value)
{
    kDefaultTimeouts = value;
}

void ClientOptions::setUseCompression(bool toggleUseEntityEncoding)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_contentEncodingUsed = toggleUseEntityEncoding;
}

bool ClientOptions::useCompression() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_contentEncodingUsed;
}

void ClientOptions::setSubsequentReconnectTries(int val)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_subsequentReconnectTries = val;
}

int ClientOptions::subsequentReconnectTries() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_subsequentReconnectTries;
}

void ClientOptions::setTotalReconnectTries(int val)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_totalReconnectTries = val;
}

int ClientOptions::totalReconnectTries() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_totalReconnectTries;
}

void ClientOptions::setUserAgent(const std::string& userAgent)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_userAgent = userAgent;
}

const std::string ClientOptions::userAgent() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_userAgent;
}

void ClientOptions::setProxyCredentials(const Credentials& credentials)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_proxyCredentials = credentials;
}

Credentials ClientOptions::proxyCredentials() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_proxyCredentials;
}

void ClientOptions::setProxyVia(
    const SocketAddress& proxyEndpoint, bool isSecure, ssl::AdapterFunc adapterFunc)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    if (proxyEndpoint.isNull())
    {
        m_proxyEndpoint.reset();
    }
    else
    {
        NX_ASSERT(proxyEndpoint.port > 0);
        m_proxyEndpoint = proxyEndpoint;
        m_isProxySecure = isSecure;
        m_proxyAdapterFunc = std::move(adapterFunc);
    }
}

std::optional<SocketAddress> ClientOptions::proxyEndpoint() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_proxyEndpoint;
}

bool ClientOptions::isProxySecure() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_isProxySecure;
}

ssl::AdapterFunc ClientOptions::proxyAdapterFunc() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_proxyAdapterFunc;
}

void ClientOptions::setDisablePrecalculatedAuthorization(bool val)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_precalculatedAuthorizationDisabled = val;
}

bool ClientOptions::disablePrecalculatedAuthorization() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_precalculatedAuthorizationDisabled;
}

void ClientOptions::setSendTimeout(std::chrono::milliseconds sendTimeout)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_timeouts.sendTimeout = sendTimeout;
}

void ClientOptions::setResponseReadTimeout(
    std::chrono::milliseconds _responseReadTimeout)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_timeouts.responseReadTimeout = _responseReadTimeout;
}

void ClientOptions::setMessageBodyReadTimeout(
    std::chrono::milliseconds messageBodyReadTimeout)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_timeouts.messageBodyReadTimeout = messageBodyReadTimeout;
}

void ClientOptions::setTimeouts(const Timeouts& timeouts)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_timeouts = timeouts;
}

void ClientOptions::setAllTimeouts(std::chrono::milliseconds timeout)
{
    setTimeouts({ timeout, timeout, timeout });
}

ClientOptions::Timeouts ClientOptions::timeouts() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_timeouts;
}

void ClientOptions::addAdditionalHeader(const std::string& key, const std::string& value)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    if (std::find(
        header::kNonRepeatableHeaders.cbegin(),
        header::kNonRepeatableHeaders.cend(),
        key)
        != header::kNonRepeatableHeaders.cend())
    {
        m_additionalHeaders.erase(key);
        m_additionalHeaders.emplace(key, value);
    }
    else
    {
        m_additionalHeaders.emplace(key, value);
    }
}

void ClientOptions::removeAdditionalHeader(const std::string& key)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_additionalHeaders.erase(key);
}

void ClientOptions::setAdditionalHeaders(HttpHeaders additionalHeaders)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_additionalHeaders = std::move(additionalHeaders);
}

HttpHeaders ClientOptions::additionalHeaders() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_additionalHeaders;
}

void ClientOptions::addRequestHeaders(const HttpHeaders& headers)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_additionalHeaders.insert(headers.begin(), headers.end());
}

void ClientOptions::setAuthType(AuthType value)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_authType = value;
}

AuthType ClientOptions::authType() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_authType;
}

void ClientOptions::setMaxNumberOfRedirects(int maxNumberOfRedirects)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_maxNumberOfRedirects = maxNumberOfRedirects;
}

int ClientOptions::maxNumberOfRedirects() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_maxNumberOfRedirects;
}

void ClientOptions::setCredentials(const Credentials& credentials)
{
    NX_WRITE_LOCKER lock(&m_mutex);
    m_credentials = credentials;
}

Credentials ClientOptions::credentials() const
{
    NX_READ_LOCKER lock(&m_mutex);
    return m_credentials;
}

void ClientOptions::assignOptions(const ClientOptions& other)
{
    if (&other == this)
        return;

    NX_WRITE_LOCKER lock(&m_mutex);
    NX_READ_LOCKER otherLock(&other.m_mutex);
    this->m_contentEncodingUsed = other.m_contentEncodingUsed;
    this->m_subsequentReconnectTries = other.m_subsequentReconnectTries;
    this->m_totalReconnectTries = other.m_totalReconnectTries;
    this->m_userAgent = other.m_userAgent;
    this->m_credentials = other.m_credentials;
    this->m_proxyCredentials = other.m_proxyCredentials;
    this->m_proxyEndpoint = other.m_proxyEndpoint;
    this->m_proxyAdapterFunc = other.m_proxyAdapterFunc;
    this->m_isProxySecure = other.m_isProxySecure;
    this->m_timeouts = other.m_timeouts;
    this->m_authType = other.m_authType;
    this->m_additionalHeaders = other.m_additionalHeaders;
    this->m_precalculatedAuthorizationDisabled = other.m_precalculatedAuthorizationDisabled;
    this->m_maxNumberOfRedirects = other.m_maxNumberOfRedirects;
}

//-------------------------------------------------------------------------------------------------

AsyncClient::AsyncClient(ssl::AdapterFunc adapterFunc): m_adapterFunc(std::move(adapterFunc))
{
    NX_VERBOSE(this, "Creating an instance...");
    SocketGlobals::instance().allocationAnalyzer().recordObjectCreation(this);
    ++SocketGlobals::instance().debugCounters().httpClientConnectionCount;
    if (!NX_ASSERT(m_adapterFunc))
        m_adapterFunc = ssl::kDefaultCertificateCheck;
}

AsyncClient::AsyncClient(
    std::unique_ptr<AbstractStreamSocket> socket, ssl::AdapterFunc adapterFunc):
    AsyncClient(std::move(adapterFunc))
{
    NX_VERBOSE(this, "Creating an instance...");
    m_socket = std::move(socket);
    if (m_socket)
    {
        bindToAioThread(m_socket->getAioThread());
        initializeMessagePipeline();
    }
}

AsyncClient::~AsyncClient()
{
    NX_VERBOSE(this, "Deleting the instance...");
    --SocketGlobals::instance().debugCounters().httpClientConnectionCount;
    SocketGlobals::instance().allocationAnalyzer().recordObjectDestruction(this);
}

const std::unique_ptr<AbstractStreamSocket>& AsyncClient::socket()
{
    return m_messagePipeline
        ? m_messagePipeline->socket()
        : m_socket;
}

std::unique_ptr<AbstractStreamSocket> AsyncClient::takeSocket()
{
    NX_ASSERT(isInSelfAioThread());

    m_harEntry.reset();

    if (m_socket)
    {
        m_socket->cancelIOSync(nx::network::aio::etNone);
        NX_VERBOSE(this, "Giving away socket %1", m_socket.get());
        SocketGlobals::instance().allocationAnalyzer().recordObjectMove(m_socket.get());
        return std::exchange(m_socket, nullptr);
    }

    if (m_messagePipeline)
    {
        auto socket = m_messagePipeline->takeSocket();
        SocketGlobals::instance().allocationAnalyzer().recordObjectMove(socket.get());
        m_messagePipeline.reset();
        NX_VERBOSE(this, "Giving away socket %1", socket.get());
        return socket;
    }

    return nullptr;
}

void AsyncClient::bindToAioThread(nx::network::aio::AbstractAioThread* aioThread)
{
    base_type::bindToAioThread(aioThread);

    if (m_socket)
        m_socket->bindToAioThread(aioThread);
    if (m_messagePipeline)
        m_messagePipeline->bindToAioThread(aioThread);
    if (m_requestBody)
        m_requestBody->bindToAioThread(aioThread);
}

bool AsyncClient::failed() const
{
    return m_state == State::sFailed || response() == nullptr;
}

void AsyncClient::setKeepAlive(const KeepAliveOptions& keepAliveOptions)
{
    if (m_socket)
    {
        if (!m_socket->setKeepAlive(keepAliveOptions))
        {
            NX_DEBUG(this, "URL %1. Error enabling TCP keep-alive: %2",
                m_contentLocationUrl, SystemError::getLastOSErrorText());
        }
    }

    m_keepAliveOptions = keepAliveOptions;
}

SystemError::ErrorCode AsyncClient::lastSysErrorCode() const
{
    if (m_lastSysErrorCode != SystemError::noError)
        return m_lastSysErrorCode;
    // Ensuring system error code is always non-zero in case of failure
    //  to simplify AsyncClient user's life.
    return failed() ? SystemError::connectionReset : SystemError::noError;
}

void AsyncClient::setOnRequestHasBeenSent(
    nx::MoveOnlyFunc<void(bool /*isRetryAfterUnauthorizedResponse*/)> handler)
{
    m_onRequestHasBeenSent = std::move(handler);
}

void AsyncClient::setOnResponseReceived(nx::MoveOnlyFunc<void()> handler)
{
    m_onResponseReceived = std::move(handler);
}

void AsyncClient::setOnSomeMessageBodyAvailable(nx::MoveOnlyFunc<void()> handler)
{
    m_onSomeMessageBodyAvailable = std::move(handler);
}

void AsyncClient::setOnDone(nx::MoveOnlyFunc<void()> handler)
{
    m_onDone = std::move(handler);
}

void AsyncClient::setRequestBody(std::unique_ptr<AbstractMsgBodySource> body)
{
    m_requestBody = std::move(body);
    if (m_requestBody)
        m_requestBody->bindToAioThread(getAioThread());
}

void AsyncClient::doGet(const nx::Url& url)
{
    doRequest(nx::network::http::Method::get, url);
}

void AsyncClient::doGet(
    const nx::Url& url,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doGet(url);
}

void AsyncClient::doHead(const nx::Url& url)
{
    doRequest(nx::network::http::Method::head, url);
}

void AsyncClient::doHead(
    const nx::Url& url,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doHead(url);
}

void AsyncClient::doPost(const nx::Url& url)
{
    doRequest(nx::network::http::Method::post, url);
}

void AsyncClient::doPost(
    const nx::Url& url,
    std::unique_ptr<AbstractMsgBodySource> body)
{
    setRequestBody(std::move(body));
    doPost(url);
}

void AsyncClient::doPost(
    const nx::Url& url,
    std::unique_ptr<AbstractMsgBodySource> body,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doPost(url, std::move(body));
}

void AsyncClient::doPost(
    const nx::Url& url,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doPost(url);
}

void AsyncClient::doPut(const nx::Url& url)
{
    doRequest(nx::network::http::Method::put, url);
}

void AsyncClient::doPut(
    const nx::Url& url,
    std::unique_ptr<AbstractMsgBodySource> body)
{
    setRequestBody(std::move(body));
    doPut(url);
}

void AsyncClient::doPut(
    const nx::Url& url,
    std::unique_ptr<AbstractMsgBodySource> body,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doPut(url, std::move(body));
}

void AsyncClient::doPut(
    const nx::Url& url,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doPut(url);
}

void AsyncClient::doPatch(const nx::Url& url)
{
    doRequest(nx::network::http::Method::patch, url);
}

void AsyncClient::doPatch(
    const nx::Url& url,
    std::unique_ptr<AbstractMsgBodySource> body)
{
    setRequestBody(std::move(body));
    doPatch(url);
}

void AsyncClient::doPatch(
    const nx::Url& url,
    std::unique_ptr<AbstractMsgBodySource> body,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doPatch(url, std::move(body));
}

void AsyncClient::doPatch(
    const nx::Url& url,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doPatch(url);
}

void AsyncClient::doDelete(const nx::Url& url)
{
    doRequest(nx::network::http::Method::delete_, url);
}

void AsyncClient::doDelete(
    const nx::Url& url,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doDelete(url);
}

void AsyncClient::doUpgrade(
    const nx::Url& url,
    const std::string& protocolToUpgradeTo)
{
    doUpgrade(url, Method::options, protocolToUpgradeTo);
}

void AsyncClient::doUpgrade(
    const nx::Url& url,
    const Method& method,
    const std::string& protocolToUpgradeTo)
{
    NX_ASSERT(url.isValid());

    resetDataBeforeNewRequest();
    m_requestUrl = url;
    m_contentLocationUrl = url;
    auto headers = additionalHeaders();
    if (headers.count("Connection") == 0)
        addAdditionalHeader("Connection", "Upgrade");
    if (headers.count("Upgrade") == 0)
        addAdditionalHeader("Upgrade", protocolToUpgradeTo);
    addAdditionalHeader("Content-Length", "0");
    composeRequest(method);
    initiateHttpMessageDelivery();
}

void AsyncClient::doUpgrade(
    const nx::Url& url,
    const std::string& protocolToUpgradeTo,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    doUpgrade(
        url,
        nx::network::http::Method::options,
        protocolToUpgradeTo,
        std::move(completionHandler));
}

void AsyncClient::doUpgrade(
    const nx::Url& url,
    const Method& method,
    const std::string& protocolToUpgradeTo,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doUpgrade(url, method, protocolToUpgradeTo);
}

void AsyncClient::doConnect(
    const nx::Url& proxyUrl,
    const std::string& targetHost)
{
    NX_ASSERT(proxyUrl.isValid());

    resetDataBeforeNewRequest();
    m_requestUrl = proxyUrl;
    m_contentLocationUrl = proxyUrl;
    composeRequest(Method::connect);

    // Previous m_request, if any, is reset by resetDataBeforeNewRequest() call above.
    // Setting request-target to the authority form ([rfc7231#4.3.6]).
    m_request.requestLine.url = url::Builder().setAuthority(targetHost);

    initiateHttpMessageDelivery();
}

void AsyncClient::doConnect(
    const nx::Url& proxyUrl,
    const std::string& targetHost,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doConnect(proxyUrl, targetHost);
}

void AsyncClient::doRequest(
    const Method& method,
    const nx::Url& urlOriginal)
{
    NX_VERBOSE(this, "Issuing request %1 %2 to %3", method, urlOriginal.path(), urlOriginal);

    nx::Url url = urlOriginal;
    NX_ASSERT(!url.host().isEmpty() || m_messagePipeline, "Url: %1", url);

    if (m_messagePipeline && url.host().isEmpty())
    {
        url.setHost(m_messagePipeline->socket()->getForeignAddress().address);
        url.setPort(m_messagePipeline->socket()->getForeignAddress().port);
    }

    NX_ASSERT(url.isValid(), "Url: %1", url);

    resetDataBeforeNewRequest();
    m_requestUrl = url;
    m_contentLocationUrl = url;
    composeRequest(method);
    if (m_requestBody)
    {
        addBodyToRequest();
    }
    else if (method == Method::post || method == Method::put)
    {
        m_request.headers.emplace("Content-Length", "0");
    }

    if (m_customRequestPrepareFunc)
        m_customRequestPrepareFunc(&m_request);

    m_harEntry = Har::instance()->log();
    if (m_harEntry)
    {
        m_harEntry->setRequest(
            method, url.toString(), m_request.requestLine.version, m_request.headers);

        if (!m_request.messageBody.empty())
            m_harEntry->setRequestBody(m_request.messageBody);
    }

    m_telemetrySpan = telemetry::HttpSpan::clientSpan(
        method.toString(), url.path().toStdString(), m_request.headers);
    auto spanScope = m_telemetrySpan.activate();

    initiateHttpMessageDelivery();
}

void AsyncClient::doRequest(
    const Method& method,
    const nx::Url& url,
    nx::MoveOnlyFunc<void()> completionHandler)
{
    m_onDone = std::move(completionHandler);
    doRequest(method, url);
}

const nx::network::http::Request& AsyncClient::request() const
{
    return m_request;
}

const Response* AsyncClient::response() const
{
    return m_response.type == MessageType::response
        ? m_response.response
        : nullptr;
}

Response AsyncClient::takeResponse()
{
    Response result;
    if (m_response.type == MessageType::response)
    {
        moveMessageBodyToResponse();
        result = std::move(*m_response.response);
        m_response.clear();
    }
    return result;
}

std::string AsyncClient::contentType() const
{
    if (m_response.type == MessageType::none)
        return "";

    auto contentTypeIter = m_response.headers().find("Content-Type");
    if (contentTypeIter == m_response.headers().end())
        return "";
    return contentTypeIter->second;
}

bool AsyncClient::hasRequestSucceeded() const
{
    if (m_state == State::sFailed)
        return false;

    if (auto resp = response())
        return StatusCode::isSuccessCode(resp->statusLine.statusCode);

    return false;
}

nx::Buffer AsyncClient::fetchMessageBodyBuffer()
{
    if (logTraffic())
        NX_VERBOSE(this, "Response message body buffer:\n%1\n\n", m_responseMessageBody);

    return std::exchange(m_responseMessageBody, {});
}

void AsyncClient::moveMessageBodyToResponse()
{
    m_response.setBody(std::move(m_responseMessageBody));
}

std::unique_ptr<AbstractMsgBodySource> AsyncClient::takeResponseBodySource()
{
    NX_VERBOSE(this, "Connection to %1 is taken as response body source",
        m_contentLocationUrl);

    m_state = State::sDone;
    if (m_harEntry)
    {
        m_harEntry->setError("Taken");
        m_harEntry.reset();
    }

    // Removing this from "connection closed" event receivers.
    m_closeSubscription.reset();

    return std::make_unique<HttpClientMessageBodySource>(
        *m_response.response,
        std::exchange(m_messagePipeline, nullptr));
}

const nx::Url& AsyncClient::url() const
{
    return m_requestUrl;
}

const nx::Url& AsyncClient::contentLocationUrl() const
{
    return m_contentLocationUrl;
}

quint64 AsyncClient::bytesRead() const
{
    return m_messagePipeline->totalBytesReceived();
}

void AsyncClient::stopWhileInAioThread()
{
    m_socket.reset();
    m_closeSubscription.reset();
    m_messagePipeline.reset();
    m_requestBody.reset();

    if (m_state == State::sReceivingResponse)
    {
        NX_VERBOSE(this, "Client is stopped while waiting for response from %1",
            m_contentLocationUrl);
    }
}

void AsyncClient::asyncConnectDone(SystemError::ErrorCode errorCode)
{
    NX_VERBOSE(this, "Connect to %1%2 completed with result %3",
        m_contentLocationUrl, proxyEndpoint() ? " via proxy " + proxyEndpoint()->toString() : "",
        errorCode);

    if (m_harEntry)
    {
        m_harEntry->markConnectDone();
        m_harEntry->setServerAddress(
            m_socket->getForeignAddress().address.toString(),
            m_socket->getForeignAddress().port);
    }

    initializeMessagePipeline();

    if (errorCode == SystemError::noError)
    {
        NX_VERBOSE(this, "Sending request \"%1\" with body of %2 bytes to %3",
            m_request.requestLine, m_request.messageBody.size(), m_contentLocationUrl);

        m_remoteEndpointWithProtocol = endpointWithProtocol(m_contentLocationUrl);
        sendRequest();
        return;
    }

    NX_DEBUG(this, "Failed to establish TCP connection to %1%2. %3",
        m_contentLocationUrl, proxyEndpoint() ? " via proxy " + proxyEndpoint()->toString() : "",
        SystemError::toString(errorCode));

    reportConnectionFailure(errorCode);
}

void AsyncClient::sendRequest()
{
    m_state = State::sSendingRequest;

    if (m_harEntry)
    {
        // If socket is reused, we will get straight here without prior `asyncConnectDone`.
        if (const auto& socket = m_messagePipeline->socket())
        {
            m_harEntry->setServerAddress(
                socket->getForeignAddress().address.toString(), socket->getForeignAddress().port);
        }
    }

    Message msg(MessageType::request);
    *msg.request = m_request;
    m_messagePipeline->sendMessage(
        std::move(msg),
        [this](auto resultCode) { onRequestSent(resultCode); });
}

void AsyncClient::reportConnectionFailure(SystemError::ErrorCode err)
{
    m_lastSysErrorCode = err;

    if (m_harEntry)
    {
        auto errorText = SystemError::toString(err);
        if (errorText.empty())
            errorText = nx::format("Connection failed with unknown error %1", err).toStdString();
        m_harEntry->setError(errorText);
        m_harEntry.reset();
    }

    m_state = State::sFailed;
    if (emitDone() != Result::proceed)
        return;

    m_socket.reset();
    m_closeSubscription.reset();
    m_messagePipeline.reset(); //< Closing failed connection so that it is not reused.
}

void AsyncClient::onRequestSent(SystemError::ErrorCode errorCode)
{
    if (errorCode != SystemError::noError)
    {
        NX_DEBUG(this, "Error sending (1) HTTP request to %1. %2",
            m_contentLocationUrl, SystemError::toString(errorCode));
        if (m_harEntry)
        {
            m_harEntry->setError(SystemError::toString(errorCode));
            m_harEntry.reset();
        }

        m_lastSysErrorCode = errorCode;

        // Attempt to reconnect if the reused connection was closed by the server.
        if (!reconnectIfAppropriate())
        {
            m_state = State::sFailed;
            if (emitDone() != Result::proceed)
                return;
            m_closeSubscription.reset();
            m_messagePipeline.reset();
        }
        return;
    }

    if (m_harEntry)
        m_harEntry->markRequestSent();

    NX_VERBOSE(this, "Request has been successfully sent to %1 from %2. %3",
        m_contentLocationUrl, m_messagePipeline->socket()->getLocalAddress(),
        logTraffic() ? request().toString() : request().requestLine.toString());

    ++m_totalRequestsSentViaCurrentConnection;
    ++m_totalRequestsSent;

    if (emitRequestHasBeenSent(m_authorizationTried) != Result::proceed)
        return;

    if (const auto& socket = m_messagePipeline->socket(); !socket->setRecvTimeout(kNoTimeout))
    {
        NX_VERBOSE(this, "Error configuring connection to %1. %2",
            m_contentLocationUrl, SystemError::getLastOSErrorText());
        if (!reconnectIfAppropriate())
        {
            m_state = State::sFailed;
            emitDone();
        }
        return;
    }

    m_state = State::sReceivingResponse;
    m_messagePipeline->startReadingConnection(timeouts().responseReadTimeout);
}

void AsyncClient::initializeMessagePipeline()
{
    m_messagePipeline = std::make_unique<AsyncMessagePipeline>(
        std::exchange(m_socket, nullptr));

    m_closeSubscription = m_messagePipeline->registerCloseHandler(
        [this](auto reason, auto /*connectionDestroyed*/) { onConnectionClosed(reason); });
    m_messagePipeline->setMessageHandler(
        [this](auto&&... args) { onMessageReceived(std::forward<decltype(args)>(args)...); });
    m_messagePipeline->setOnSomeMessageBodyAvailable(
        [this](auto&&... args) { onSomeMessageBodyAvailable(std::forward<decltype(args)>(args)...); });
    m_messagePipeline->setOnMessageEnd(
        [this](auto&&... args) { onMessageEnd(std::forward<decltype(args)>(args)...); });

    m_isPersistentConnection = false;
}

void AsyncClient::onMessageReceived(Message message)
{
    if (isIgnoringCurrentMessage())
        return;

    if (message.type != nx::network::http::MessageType::response)
    {
        NX_DEBUG(this, "Received unexpected message of type %1 from %2 while expecting response! "
            "Ignoring...", message.type, m_contentLocationUrl);
        m_state = State::sFailed;
        if (m_harEntry)
        {
            m_harEntry->setError("Unexpected message type");
            m_harEntry.reset();
        }
        emitDone();
        return;
    }

    auto spanScope = m_telemetrySpan.activate();

    m_response = std::move(message);

    const auto connectionHeader =
        nx::network::http::getHeaderValue(m_response.headers(), header::kConnection);
    m_isPersistentConnection = m_response.version() == nx::network::http::http_1_1
        && nx::utils::stricmp(connectionHeader, "close") != 0;

    m_serverKeepAliveTimeout = std::chrono::milliseconds::zero();
    if (m_isPersistentConnection)
    {
        // RFC 7230 (A.1.2): the server may close an idle persistent connection after the
        // timeout given in the Keep-Alive header.
        const auto keepAliveHeader =
            nx::network::http::getHeaderValue(m_response.headers(), header::kKeepAlive);
        if (header::KeepAlive keepAlive; !keepAliveHeader.empty()
            && keepAlive.parse(keepAliveHeader)
            && keepAlive.timeout > std::chrono::seconds::zero())
        {
            m_serverKeepAliveTimeout = keepAlive.timeout;
        }
    }

    if (isMalformed(*m_response.response))
    {
        m_state = State::sFailed;
        if (m_harEntry)
        {
            m_harEntry->setError("Malformed response");
            m_harEntry.reset();
        }
        emitDone();
        return;
    }

    m_telemetrySpan.setStatusCode(m_response.response->statusLine.statusCode);

    std::string responseText;
    if (logTraffic())
    {
        responseText = m_response.response->toString();
    }
    else
    {
        responseText = m_response.response->statusLine.toString();
        if (!isSuccessCode(m_response.response->statusLine.statusCode) &&
            m_response.response->messageBody.size() > 0)
        {
            responseText += ", body: " + m_response.response->messageBody.toString();
        }
    }

    if (m_harEntry)
    {
        m_harEntry->setResponseHeaders(
            m_response.response->statusLine,
            m_response.response->headers);
    }

    NX_VERBOSE(this, "Response headers from %1 has been successfully read: %2",
        m_contentLocationUrl,
        nx::utils::trim(responseText, "\r\n"));

    if (repeatRequestIfNeeded(*m_response.response))
        return;

    m_state = State::sResponseReceived;
    if (emitResponseReceived() != Result::proceed)
        return;

    const bool messageBodyAllowed = Method::isMessageBodyAllowedInResponse(
        m_request.requestLine.method,
        StatusCode::Value(m_response.response->statusLine.statusCode));

    const bool messageHasMessageBody =
        (m_messagePipeline->parser().streamReader().state() == HttpStreamReader::ReadState::readingMessageBody) ||
        (m_messagePipeline->parser().streamReader().state() == HttpStreamReader::ReadState::pullingLineEndingBeforeMessageBody);
    NX_ASSERT(m_messagePipeline->parser().streamReader().messageBodyBufferSize() == 0);

    if (!messageBodyAllowed && messageHasMessageBody)
    {
        // NOTE: The parser cannot make this decision due to the lack of
        // information (the request method).
        m_messagePipeline->parser().streamReader().forceEndOfMsgBody();
    }

    if (messageBodyAllowed && messageHasMessageBody)
    {
        m_messagePipeline->setInactivityTimeout(timeouts().messageBodyReadTimeout);
        m_state = State::sReadingMessageBody;
    }
}

void AsyncClient::onSomeMessageBodyAvailable(nx::Buffer buffer)
{
    NX_VERBOSE(this, "%1 message body bytes have been received from %2",
        buffer.size(), m_contentLocationUrl);

    if (isIgnoringCurrentMessage())
        return;

    m_responseMessageBodySize += buffer.size();
    m_responseMessageBody += std::move(buffer);

    emitSomeMessageBodyAvailable();
}

void AsyncClient::onMessageEnd()
{
    // NOTE: There is no "messageBegin" event which would increment m_currentMessageNumber,
    // so emulating it here.

    const auto ignore = isIgnoringCurrentMessage();
    ++m_messageReceivedThroughTheCurrentConnectionCount;
    m_connectionIdleTimer.restart();
    if (ignore)
    {
        ++m_currentMessageNumber;
        return;
    }

    m_state = State::sDone;

    if (m_harEntry)
    {
        m_harEntry->setResponseBody(m_responseMessageBody);
        m_harEntry->setResponseBodySize(
            m_messagePipeline->parser().streamReader().messageBodyBytesRead());
        m_harEntry->setResponseContentSize(m_responseMessageBodySize);
        m_harEntry.reset();
    }

    const auto handlerInvocationResult = emitDone();
    if (handlerInvocationResult != Result::proceed)
        return;

    ++m_currentMessageNumber;

    // User did not schedule new request.
    m_messagePipeline->stopReadingConnection();
}

void AsyncClient::onConnectionClosed(SystemError::ErrorCode errorCode)
{
    // If pipeline is already null, we're being called during destruction/reconnect - ignore.
    // This can happen when m_messagePipeline.reset() triggers close handlers during its destruction.
    if (!m_messagePipeline)
        return;

    NX_VERBOSE(this, "Connection is closed in state %1. Url %2. %3",
        toString(m_state), m_contentLocationUrl, SystemError::toString(errorCode));

    if (m_state == State::sInit || m_state == State::sWaitingConnectToHost)
        return;

    m_lastSysErrorCode = errorCode;

    if (m_harEntry)
    {
        m_harEntry->setError(SystemError::toString(errorCode));
        m_harEntry.reset();
    }

    if (m_state == State::sDone)
        return;

    // Reconnecting only in case of failure.
    if (reconnectIfAppropriate())
        return;

    if (m_state != State::sFailed)
    {
        m_state = State::sFailed;
        NX_VERBOSE(this, "Moved to state %1", toString(m_state));

        if (emitDone() != Result::proceed)
            return;
    }

    m_messagePipeline.reset();   //< Closing failed socket so that it is not reused.
}

void AsyncClient::resetDataBeforeNewRequest()
{
    ++m_requestSequence;
    m_authorizationTried = false;
    m_proxyAuthorizationTried = false;
    m_ha1RecalcTried = false;
    m_cachedAuthorizationSent = false;
    m_numberOfRedirectsTried = 0;
    m_request = nx::network::http::Request();
    m_responseMessageBody.clear();
    m_responseMessageBodySize = 0;
    m_response = Message();
}

int AsyncClient::totalRequestsSentViaCurrentConnection() const
{
    return m_totalRequestsSentViaCurrentConnection;
}

int AsyncClient::totalRequestsSent() const
{
    return m_totalRequestsSent;
}

void AsyncClient::initiateHttpMessageDelivery()
{
    const auto connectionReusePolicy = getConnectionReusePolicy();
    if (connectionReusePolicy == ConnectionReusePolicy::noReuse)
    {
        m_lastReportedMessageNumber = -1;
        m_lastSysErrorCode = SystemError::noError;
        m_totalRequestsSentViaCurrentConnection = 0;
        m_messageReceivedThroughTheCurrentConnectionCount = 0;
        m_currentMessageNumber = 0;
        m_serverKeepAliveTimeout = std::chrono::milliseconds::zero();
        m_connectionIdleTimer.invalidate();
    }

    ++m_totalRequestsScheduled;
    // NOTE: The message number is counting from zero.
    m_awaitedMessageNumber = m_totalRequestsSentViaCurrentConnection;

    m_state = State::sInit;

    dispatch(
        [this, connectionReusePolicy]()
        {
            auto spanScope = m_telemetrySpan.activate();

            switch (connectionReusePolicy)
            {
                case ConnectionReusePolicy::establishedPipeline:
                    NX_VERBOSE(this, "Sending request %1 (url %2) via reused connection",
                        m_request.requestLine, m_contentLocationUrl);

                    m_remoteEndpointWithProtocol = endpointWithProtocol(m_contentLocationUrl);
                    sendRequest();
                    break;

                case ConnectionReusePolicy::rawConnection:
                    sendRequestOverExternalConnection();
                    break;

                case ConnectionReusePolicy::noReuse:
                    m_closeSubscription.reset();
                    m_messagePipeline.reset();
                    initiateTcpConnection();
                    break;
            }
        });
}

AsyncClient::ConnectionReusePolicy AsyncClient::getConnectionReusePolicy() const
{
    if (m_messagePipeline && m_isPersistentConnection && !isPersistentConnectionExpired()
        && m_remoteEndpointWithProtocol == endpointWithProtocol(m_contentLocationUrl)
        && m_lastSysErrorCode == SystemError::noError)
    {
        return ConnectionReusePolicy::establishedPipeline;
    }

    if (m_messagePipeline && m_totalRequestsScheduled == 0)
        return ConnectionReusePolicy::rawConnection;

    return ConnectionReusePolicy::noReuse;
}

bool AsyncClient::isPersistentConnectionExpired() const
{
    if (m_serverKeepAliveTimeout <= std::chrono::milliseconds::zero()
        || !m_connectionIdleTimer.isValid())
    {
        return false;
    }

    // The server closes a connection that has been idle for the advertised Keep-Alive timeout.
    // A request sent over it normally fails with FIN/RST and is resent over a new connection.
    // But a server that has leaked the descriptor to a child process sends nothing: the request
    // is acknowledged by the kernel, never read, and the client waits for the whole response
    // timeout. So a connection idle for (almost) the timeout is not reused at all.
    const auto idleTime = m_connectionIdleTimer.elapsed();
    if (idleTime + kKeepAliveTimeoutSafetyMargin < m_serverKeepAliveTimeout)
        return false;

    NX_VERBOSE(this,
        "Not reusing connection to %1: idle for %2, server Keep-Alive timeout %3",
        m_remoteEndpointWithProtocol,
        idleTime,
        m_serverKeepAliveTimeout);
    return true;
}

void AsyncClient::sendRequestOverExternalConnection()
{
    NX_VERBOSE(this, "Sending request %1 (url %2) via external connection",
        m_request.requestLine, m_contentLocationUrl);

    if (!configureSocket(m_messagePipeline->socket().get()))
    {
        return post([this, err = SystemError::getLastOSErrorCode()]()
        {
            NX_DEBUG(this, "Error configuring connection to %1. %2",
                m_contentLocationUrl, SystemError::toString(err));
            reportConnectionFailure(err);
        });
    }

    m_remoteEndpointWithProtocol = endpointWithProtocol(m_contentLocationUrl);
    sendRequest();
}

bool AsyncClient::configureSocket(AbstractStreamSocket* connection)
{
    if (!connection->setNonBlockingMode(true) ||
        !connection->setSendTimeout(timeouts().sendTimeout) ||
        !connection->setRecvTimeout(timeouts().responseReadTimeout))
    {
        NX_VERBOSE(this, "Error configuring connection to %1. %2",
            m_contentLocationUrl, SystemError::getLastOSErrorText());
        return false;
    }

    return true;
}

void AsyncClient::initiateTcpConnection()
{
    NX_ASSERT(!m_socket);

    m_state = State::sInit;

    SocketAddress remoteAddress;
    bool isSecureConnection = false;
    if (proxyEndpoint())
    {
        remoteAddress = *proxyEndpoint();
        isSecureConnection = isProxySecure();
    }
    else
    {
        remoteAddress = nx::network::url::getEndpoint(m_contentLocationUrl);
        isSecureConnection = m_contentLocationUrl.scheme() == nx::network::http::kSecureUrlSchemeName;
    }

    if (remoteAddress.port == 0)
        remoteAddress.port = nx::network::http::defaultPort(isSecureConnection);

    const int ipVersion =
        (bool) HostAddress(m_contentLocationUrl.host().toStdString()).isPureIpV6()
        ? AF_INET6
        : SocketFactory::tcpClientIpVersion();

    m_socket =
        SocketFactory::createStreamSocket(proxyEndpoint() ? proxyAdapterFunc() : m_adapterFunc,
            isSecureConnection, nx::network::NatTraversalSupport::enabled, ipVersion);
    m_socket->bindToAioThread(getAioThread());
    if (m_keepAliveOptions)
    {
        if (!m_socket->setKeepAlive(*m_keepAliveOptions))
        {
            NX_DEBUG(this, "URL %1. Error enabling TCP keep-alive: %2",
                m_contentLocationUrl, SystemError::getLastOSErrorText());
        }
    }

    NX_VERBOSE(this, "Opening connection to %1. url %2, socket %3",
        remoteAddress, m_contentLocationUrl, m_socket->handle());

    if (!configureSocket(m_socket.get()))
        return post([this, err = SystemError::getLastOSErrorCode()]() { asyncConnectDone(err); });

    m_state = State::sWaitingConnectToHost;
    if (m_harEntry)
        m_harEntry->markConnectStart();

    m_socket->connectAsync(
        remoteAddress,
        [this](auto result) { asyncConnectDone(result); });
}

void AsyncClient::stopReading()
{
    NX_ASSERT(isInSelfAioThread());

    m_messagePipeline->stopReadingConnection();
    m_readingCeased = true;
}

void AsyncClient::resumeReading()
{
    NX_ASSERT(isInSelfAioThread());

    if (m_readingCeased)
    {
        const auto timeout = (m_state == State::sReadingMessageBody)
            ? timeouts().messageBodyReadTimeout
            : timeouts().responseReadTimeout;

        m_messagePipeline->startReadingConnection(timeout);
        m_readingCeased = false;
    }
}

bool AsyncClient::isReading()
{
    NX_ASSERT(isInSelfAioThread());
    return !m_readingCeased;
}

bool AsyncClient::isMalformed(const nx::network::http::Response& response) const
{
    if (response.statusLine.statusCode == StatusCode::switchingProtocols)
    {
        if (nx::network::http::getHeaderValue(response.headers, "Upgrade").empty())
        {
            NX_DEBUG(this, "Received malformed response from %1. "
                "Status code is %2 and no Upgrade header present",
                m_contentLocationUrl, response.statusLine.statusCode);
            return true;
        }
    }

    return false;
}

bool AsyncClient::repeatRequestIfNeeded(const Response& response)
{
    switch (response.statusLine.statusCode)
    {
        case StatusCode::unauthorized:
        {
            const bool cachedAuthorizationRejected =
                std::exchange(m_cachedAuthorizationSent, false);
            if (!m_ha1RecalcTried &&
                response.headers.find(Qn::REALM_HEADER_NAME) != response.headers.cend())
            {
                m_authorizationTried = false;
                m_ha1RecalcTried = true;
            }

            if (!m_authorizationTried && (!credentials().username.empty() || !credentials().authToken.empty()))
            {
                //trying authorization
                if (resendRequestWithAuthorization(response))
                    return true;
            }

            // Some servers reject a reused nonce without a new challenge: ask for one.
            if (cachedAuthorizationRejected)
            {
                removeHeader(&m_request.headers, header::Authorization::NAME);
                initiateHttpMessageDelivery();
                return true;
            }

            break;
        }

        case StatusCode::proxyAuthenticationRequired:
        {
            if (!m_proxyAuthorizationTried &&
                (!proxyCredentials().username.empty() || !proxyCredentials().authToken.empty()))
            {
                if (resendRequestWithAuthorization(response, true))
                    return true;
            }
            break;
        }

        case StatusCode::movedPermanently:
        case StatusCode::found:
        case StatusCode::seeOther:
        case StatusCode::temporaryRedirect:
        case StatusCode::permanentRedirect:
            return sendRequestToNewLocation(response);

        default:
            break;
    }

    return false;
}

bool AsyncClient::sendRequestToNewLocation(const Response& response)
{
    if (m_numberOfRedirectsTried >= maxNumberOfRedirects())
        return false;
    ++m_numberOfRedirectsTried;

    // For now, using first Location if many have been provided in response.
    const auto locationIter = response.headers.find("Location");
    if (locationIter == response.headers.end())
        return false;

    NX_VERBOSE(this, nx::format("Redirect to location [ %1 ] from [ %2 ]").args(
        locationIter->second, m_contentLocationUrl));

    m_authorizationTried = false;
    m_ha1RecalcTried = false;

    nx::Url newUrl(locationIter->second);
    if (newUrl.host().isEmpty())
    {
        newUrl.setHost(m_contentLocationUrl.host());
        newUrl.setPort(m_contentLocationUrl.port());
        newUrl.setScheme(m_contentLocationUrl.scheme());
    }
    m_contentLocationUrl = newUrl;

    const auto method = m_request.requestLine.method;
    composeRequest(method);
    initiateHttpMessageDelivery();
    return true;
}

void AsyncClient::composeRequest(const Method& httpMethod)
{
    const bool useHttp11 = true;   //TODO #akolesnikov check if we need it (e.g. we using keep-alive or requesting live capture)

    prepareRequestLine(useHttp11, httpMethod);

    // Adding user credentials.
    if (!m_contentLocationUrl.userName().isEmpty())
    {
        auto tmp = credentials();
        tmp.username = m_contentLocationUrl.userName().toStdString();
        setCredentials(tmp);
    }
    else
    {
        m_contentLocationUrl.setUserName(credentials().username);
    }

    if (!m_contentLocationUrl.password().isEmpty())
    {
        auto tmp = credentials();
        tmp.authToken.setPassword(m_contentLocationUrl.password().toStdString());
        setCredentials(tmp);
    }
    else if (credentials().authToken.isPassword())
    {
        m_contentLocationUrl.setPassword(credentials().authToken.value);
    }

    prepareRequestHeaders(useHttp11, httpMethod);
}

void AsyncClient::prepareRequestLine(
    bool useHttp11,
    const Method& httpMethod)
{
    m_request.requestLine.method = httpMethod;

    if (proxyEndpoint())
    {
        m_request.requestLine.url = m_contentLocationUrl;
    }
    else //< If no proxy specified then erasing http://host:port from request url.
    {
        if (httpMethod == nx::network::http::Method::options && m_contentLocationUrl.path().isEmpty())
            m_request.requestLine.url = "*";
        else
            m_request.requestLine.url = m_contentLocationUrl.path();
        m_request.requestLine.url.setQuery(m_contentLocationUrl.query());
        m_request.requestLine.url.setFragment(m_contentLocationUrl.fragment());
    }
    m_request.requestLine.version = useHttp11 ? nx::network::http::http_1_1 : nx::network::http::http_1_0;
}

void AsyncClient::prepareRequestHeaders(
    bool useHttp11,
    const Method& httpMethod)
{
    nx::network::http::insertOrReplaceHeader(
        &m_request.headers,
        HttpHeader(
            "Date", nx::utils::formatDateTimeLockFree(nx::utils::utcTime().time_since_epoch())));

    nx::network::http::insertOrReplaceHeader(
        &m_request.headers,
        HttpHeader(
            "User-Agent",
            userAgent().empty() ? nx::network::http::userAgentString() : userAgent()));
    auto headers = additionalHeaders();
    if (useHttp11)
    {
        if (httpMethod == nx::network::http::Method::get || httpMethod == nx::network::http::Method::head)
        {
            if (useCompression() && headers.count("Accept-Encoding") == 0)
            {
                http::insertOrReplaceHeader(
                    &m_request.headers,
                    HttpHeader("Accept-Encoding", "gzip"));
            }
        }

        if (headers.count("Connection") == 0)
        {
            nx::network::http::insertOrReplaceHeader(
                &m_request.headers,
                HttpHeader("Connection", "keep-alive"));
        }

        if (headers.count("Host") == 0)
            insertOrReplaceHeader(&m_request.headers, header::Host(url::getEndpoint(m_contentLocationUrl)));
    }

    // It is not correct just to replace headers because there
    // could be multiple headers with same name in m_additionalHeaders.
    for (const auto& header: headers)
        m_request.headers.erase(header.first);
    m_request.headers.insert(headers.cbegin(), headers.cend());

    addAppropriateAuthenticationInformation();
}

void AsyncClient::addAppropriateAuthenticationInformation()
{
    // Adding X-Nx-User-Name to help server to port data from 2.1 to 2.3 and to 3.0
    // (generate user's digest after changing realm).
    // TODO: #akolesnikov Remove it after version prior to 3.0 support is over.
    if (!credentials().username.empty() &&
        m_request.headers.find(Qn::CUSTOM_USERNAME_HEADER_NAME) == m_request.headers.end())
    {
        nx::network::http::insertOrReplaceHeader(
            &m_request.headers,
            HttpHeader(Qn::CUSTOM_USERNAME_HEADER_NAME, credentials().username));
    }

    if (proxyCredentials().authToken.isBearerToken())
    {
        header::BearerAuthorization bearerAuthorization(proxyCredentials().authToken.value);
        nx::network::http::insertOrReplaceHeader(
            &m_request.headers,
            nx::network::http::HttpHeader(
                header::kProxyAuthorization, bearerAuthorization.serialized()));
    }

    if (credentials().authToken.isBearerToken())
    {
        header::BearerAuthorization bearerAuthorization(credentials().authToken.value);
        nx::network::http::insertOrReplaceHeader(
            &m_request.headers,
            nx::network::http::HttpHeader(
                header::Authorization::NAME,
                bearerAuthorization.serialized()));
        return;
    }

    if (disablePrecalculatedAuthorization() || credentials().username.empty())
        return;

    // Not using Basic authentication by default, since it is not secure.
    nx::network::http::removeHeader(&m_request.headers, header::Authorization::NAME);

    if (authType() == AuthType::authBasic && credentials().authToken.isPassword())
    {
        addBasicAuthorizationToRequest();
    }
    else
    {
        // If there is a server' nonce in the cache, then calculating Digest response right now.
        const auto cachedServerResponse = AuthInfoCache::instance().getServerResponse(
            url::getEndpoint(m_contentLocationUrl),
            server::Role::resourceServer,
            credentials().username);

        if (cachedServerResponse &&
            cachedServerResponse->authScheme == header::AuthScheme::digest)
        {
            m_cachedAuthorizationSent = addDigestAuthorizationToRequest(
                url::getEndpoint(m_contentLocationUrl),
                server::Role::resourceServer,
                credentials(),
                *cachedServerResponse,
                header::Authorization::NAME);
        }
    }
}

void AsyncClient::addBodyToRequest()
{
    if (!m_requestBody)
        return;

    m_request.headers.emplace("Content-Type", m_requestBody->mimeType());
    if (m_requestBody->contentLength())
    {
        m_request.headers.emplace(
            "Content-Length",
            std::to_string(*m_requestBody->contentLength()));
    }
    // TODO: #akolesnikov Support chunked encoding & compression.

    // TODO: #akolesnikov Add support for any body.
    NX_CRITICAL(
        dynamic_cast<AbstractMsgBodySource*>(m_requestBody.get()) != nullptr,
        "Only fixed request body supported at the moment");
    m_requestBody->readAsync(
        [this](SystemError::ErrorCode /*sysErrorCode*/, nx::Buffer buffer)
        {
            m_request.messageBody = std::move(buffer);
        });
}

bool AsyncClient::isIgnoringCurrentMessage() const
{
    return
        // Awaiting the next message already. Just skipping the current one.
        m_awaitedMessageNumber > m_messageReceivedThroughTheCurrentConnectionCount ||
        // Have already invoked "request completed" handler.
        m_lastReportedMessageNumber >= m_messageReceivedThroughTheCurrentConnectionCount;
}

void AsyncClient::setCustomRequestPrepareFunc(CustomRequestPrepareFunc func)
{
    m_customRequestPrepareFunc = std::move(func);
}

bool AsyncClient::reconnectIfAppropriate()
{
    // Reconnecting only if persistent connection has been closed by the remote side during
    // the inactivity interval (the period between two requests).
    // Checking that at least one response was successfully received through the connection.

    if ((m_state == State::sSendingRequest || m_state == State::sReceivingResponse) &&
        m_messageReceivedThroughTheCurrentConnectionCount > 0)
    {
        m_closeSubscription.reset();
        m_messagePipeline.reset();
        initiateHttpMessageDelivery();
        return true;
    }

    return false;
}

std::string AsyncClient::endpointWithProtocol(const nx::Url& url)
{
    return nx::format("%1://%2:%3").args(url.scheme(), url.host(),
        url.port(nx::network::http::defaultPortForScheme(url.scheme().toStdString()))).toStdString();
}

static std::optional<header::WWWAuthenticate> extractAuthenticateHeader(
    const HttpHeaders& headers, bool isProxy, AuthType authType)
{
    const std::string authenticateHeaderName = isProxy ? "Proxy-Authenticate" : "WWW-Authenticate";

    std::optional<header::WWWAuthenticate> result;
    const auto [authHeaderBegin, authHeaderEnd] = headers.equal_range(authenticateHeaderName);
    for (HttpHeaders::const_iterator it = authHeaderBegin; it != authHeaderEnd; it++)
    {
        result = header::WWWAuthenticate();
        if (!result->parse(it->second))
        {
            NX_INFO(typeid(AsyncClient), "Error while parsing %1 header: '%2'. Skipping it.",
                authenticateHeaderName, it->second);
            continue;
        }

        auto authScheme = result->authScheme;
        if (authType == AuthType::authBasic && authScheme == header::AuthScheme::basic)
            return result;
        if (authType == AuthType::authDigest && authScheme == header::AuthScheme::digest)
            return result;

        // Try to use digest if both are available.
        if (authType == AuthType::authBasicAndDigest && authScheme == header::AuthScheme::digest)
            return result;
    }

    // Lets use basic auth if digest header is not available.
    if (authType == AuthType::authBasicAndDigest)
        return result;
    return std::nullopt;
}

bool AsyncClient::resendRequestWithAuthorization(
    const nx::network::http::Response& response,
    bool isProxy)
{
    // If response contains WWW-Authenticate with Digest authentication, generating
    // "Authorization: Digest" header and adding it to custom headers.
    NX_ASSERT(response.statusLine.statusCode == StatusCode::unauthorized ||
        response.statusLine.statusCode == StatusCode::proxyAuthenticationRequired);

    const std::string authorizationHeaderName =
        isProxy ? std::string("Proxy-Authorization") : header::Authorization::NAME;
    const auto credentialsToUse = isProxy ? proxyCredentials() : credentials();

    auto wwwAuthenticateHeader = extractAuthenticateHeader(response.headers, isProxy, authType());
    if (!wwwAuthenticateHeader)
        return false;

    if (wwwAuthenticateHeader->authScheme == header::AuthScheme::digest)
    {
        const auto& serverEndpoint = isProxy && proxyEndpoint()
            ? *proxyEndpoint()
            : url::getEndpoint(m_contentLocationUrl);
        const auto serverRole = isProxy ? server::Role::proxy : server::Role::resourceServer;

        AuthInfoCache::instance().cacheServerResponse(
            serverEndpoint,
            serverRole,
            credentialsToUse.username,
            *wwwAuthenticateHeader);

        if (!addDigestAuthorizationToRequest(
                serverEndpoint,
                serverRole,
                credentialsToUse,
                *wwwAuthenticateHeader,
                authorizationHeaderName))
        {
            return false;
        }
    }
    else if (wwwAuthenticateHeader->authScheme == header::AuthScheme::basic &&
        (credentialsToUse.authToken.isPassword() || credentialsToUse.authToken.empty()))
    {
        addBasicAuthorizationToRequest();
    }

    doSomeCustomLogic(response, &m_request);

    if (isProxy)
        m_proxyAuthorizationTried = true;
    else
        m_authorizationTried = true;
    initiateHttpMessageDelivery();
    return true;
}

bool AsyncClient::addDigestAuthorizationToRequest(
    const SocketAddress& serverEndpoint,
    server::Role serverRole,
    const Credentials& credentials,
    const header::WWWAuthenticate& authenticateHeader,
    std::string_view authorizationHeaderName)
{
    int nonceCount = 1;
    if (const auto nonceIter = authenticateHeader.params.find("nonce");
        nonceIter != authenticateHeader.params.end())
    {
        nonceCount = NonceCache::instance().getNonceCount(
            serverEndpoint, serverRole, nonceIter->second);
    }

    const auto authorization = generateDigestAuthorization(
        m_request,
        credentials,
        authenticateHeader,
        nonceCount);
    if (!authorization)
    {
        NX_VERBOSE(this, "Failed to generate Authorization header for URL %1, username %2",
            m_contentLocationUrl, credentials.username);
        return false;
    }

    nx::network::http::insertOrReplaceHeader(
        &m_request.headers,
        nx::network::http::HttpHeader(
            authorizationHeaderName,
            authorization->serialized()));

    return true;
}

void AsyncClient::addBasicAuthorizationToRequest()
{
    header::BasicAuthorization basicAuthorization(
        credentials().username,
        credentials().authToken.value);
    nx::network::http::insertOrReplaceHeader(
        &m_request.headers,
        nx::network::http::HttpHeader(
            header::Authorization::NAME,
            basicAuthorization.serialized()));
}

void AsyncClient::doSomeCustomLogic(
    const nx::network::http::Response& response,
    Request* const request)
{
    // TODO: #akolesnikov This method is not part of http, so it should not be in this class.

    if (!credentials().authToken.isPassword())
        return;

    auto realmIter = response.headers.find(Qn::REALM_HEADER_NAME);
    if (realmIter == response.headers.end())
        return;

    // Calculating user's digest with new realm.
    const auto newRealmDigest = calcHa1(
        credentials().username,
        realmIter->second,
        credentials().authToken.value);
    const auto cryptSha512Hash = nx::crypt::linuxCryptSha512(
        QByteArray::fromStdString(credentials().authToken.value),
        nx::crypt::generateSalt(nx::crypt::kLinuxCryptSaltLength));

    nx::network::http::insertOrReplaceHeader(
        &request->headers,
        HttpHeader(Qn::HA1_DIGEST_HEADER_NAME, newRealmDigest));
    nx::network::http::insertOrReplaceHeader(
        &request->headers,
        HttpHeader(Qn::CRYPT_SHA512_HASH_HEADER_NAME, cryptSha512Hash));
    nx::network::http::insertOrReplaceHeader(
        &request->headers,
        HttpHeader(Qn::REALM_HEADER_NAME, realmIter->second));
}

const char* AsyncClient::toString(State state)
{
    switch (state)
    {
    case State::sInit:
        return "init";
    case State::sWaitingConnectToHost:
        return "waitingConnectToHost";
    case State::sSendingRequest:
        return "sendingRequest";
    case State::sReceivingResponse:
        return "receivingResponse";
    case State::sResponseReceived:
        return "responseReceived";
    case State::sReadingMessageBody:
        return "readingMessageBody";
    case State::sFailed:
        return "failed";
    case State::sDone:
        return "done";
    default:
        return "unknown";
    }
}

AsyncClient::Result AsyncClient::emitDone()
{
    m_lastReportedMessageNumber = m_currentMessageNumber;

    auto span = m_telemetrySpan; //< AsyncClient may be destroyed during `invokeHandler`.

    const auto result = invokeHandler(m_onDone);

    span.end();

    return result;
}

AsyncClient::Result AsyncClient::emitRequestHasBeenSent(bool authorizationTried)
{
    return invokeHandler(m_onRequestHasBeenSent, authorizationTried);
}

AsyncClient::Result AsyncClient::emitResponseReceived()
{
    return invokeHandler(m_onResponseReceived);
}

AsyncClient::Result AsyncClient::emitSomeMessageBodyAvailable()
{
    return invokeHandler(m_onSomeMessageBodyAvailable);
}

template<typename ... Args>
AsyncClient::Result AsyncClient::invokeHandler(
    nx::MoveOnlyFunc<void(Args...)>& handler,
    Args... args)
{
    if (!handler)
        return Result::proceed;

    auto span = m_telemetrySpan;
    auto spanScope = span.activate();

    const auto requestSequenceBak = m_requestSequence.load();
    nx::utils::InterruptionFlag::Watcher objectDestructionWatcher(&m_objectDestructionFlag);

    handler(args...);

    if (objectDestructionWatcher.interrupted())
    {
        span.end();
        return Result::thisDestroyed;
    }

    if (m_requestSequence != requestSequenceBak)
    {
        span.end();
        return Result::newRequestScheduled;
    }

    if (!m_socket && !m_messagePipeline)
    {
        span.end();
        return Result::cancelled;
    }

    return Result::proceed;
}

ssl::AdapterFunc AsyncClient::setAdapterFunc(ssl::AdapterFunc adapterFunc)
{
    if (NX_ASSERT(adapterFunc))
        return std::exchange(m_adapterFunc, std::move(adapterFunc));
    return m_adapterFunc;
}

const ssl::AdapterFunc& AsyncClient::adapterFunc() const
{
    return m_adapterFunc;
}

void AsyncClient::setForceTrafficLogging(bool value)
{
    forceTrafficLogging = value;
}

} // namespace nx::network::http
