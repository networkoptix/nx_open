// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <functional>
#include <set>
#include <thread>

#include <gtest/gtest.h>

#include <nx/network/connection_cache.h>
#include <nx/network/http/buffer_source.h>
#include <nx/network/http/global_context.h>
#include <nx/network/http/http_client.h>
#include <nx/network/http/server/handler/http_server_handler_create_tunnel.h>
#include <nx/network/http/server/proxy/proxy_handler.h>
#include <nx/network/http/server/proxy/proxy_worker.h>
#include <nx/network/http/test_http_server.h>
#include <nx/network/test_support/http_resource_storage.h>
#include <nx/network/test_support/synchronous_tcp_server.h>
#include <nx/network/url/url_builder.h>
#include <nx/network/url/url_parse_helper.h>
#include <nx/utils/thread/mutex.h>
#include <nx/utils/thread/sync_queue.h>
#include <nx/utils/time.h>

namespace nx::network::http::server::proxy::test {

class IncompleteBodySource:
    public BufferSource
{
    using base_type = BufferSource;

public:
    using base_type::base_type;

    virtual std::optional<uint64_t> contentLength() const override
    {
        return *base_type::contentLength() * 2;
    }
};

//-------------------------------------------------------------------------------------------------

class BodyWithoutContentLengthSource:
    public BufferSource
{
    using base_type = BufferSource;

public:
    using base_type::base_type;

    virtual std::optional<uint64_t> contentLength() const override
    {
        return std::nullopt;
    }
};

//-------------------------------------------------------------------------------------------------

class AuditedResourceStorage: public http::test::ResourceStorage
{
public:
    void setAuditFunc(std::function<void(const RequestContext&)> func)
    {
        m_func = std::move(func);
    }

    virtual void registerHttpHandlers(
        AbstractMessageDispatcher* dispatcher,
        const std::string& basePath) override
    {
        setBasePath(basePath);

        dispatcher->registerRequestProcessorFunc(
            Method::post,
            kAnyPath,
            [this](RequestContext requestContext, RequestProcessedHandler handler)
            {
                if (m_func)
                    m_func(requestContext);
                postResource(std::move(requestContext), std::move(handler));
            });

        dispatcher->registerRequestProcessorFunc(
            Method::put,
            kAnyPath,
            [this](RequestContext requestContext, RequestProcessedHandler handler)
            {
                if (m_func)
                    m_func(requestContext);
                postResource(std::move(requestContext), std::move(handler));
            });

        dispatcher->registerRequestProcessorFunc(
            Method::get,
            kAnyPath,
            [this](RequestContext requestContext, RequestProcessedHandler handler)
            {
                if (m_func)
                    m_func(requestContext);
                getResource(std::move(requestContext), std::move(handler));
            });

        dispatcher->registerRequestProcessorFunc(
            Method::delete_,
            kAnyPath,
            [this](RequestContext requestContext, RequestProcessedHandler handler)
            {
                if (m_func)
                    m_func(requestContext);
                deleteResource(std::move(requestContext), std::move(handler));
            });
    }

private:
    std::function<void(const RequestContext&)> m_func;
};

//-------------------------------------------------------------------------------------------------

static constexpr char kResourcePath[] = "/resource";
static constexpr char kResourceWithoutContentLengthPath[] = "/resource-2";
static constexpr char kSaveStreamingRequestBodyPath[] = "/save-streaming-request-body";

class HttpProxy:
    public ::testing::Test
{
protected:
    virtual void SetUp() override
    {
        m_socketReusesCount = 0;
        m_socketCreationsCount = 0;
        startTargetServer();
        startProxyServer();
    }

    virtual void TearDown() override
    {
        m_targetServer.reset();
        m_proxyServer.reset();
    }

    void whenRequestResource()
    {
        downloadResource(kResourcePath);
    }

    void whenRequestResourceWithoutContentLength()
    {
        downloadResource(kResourceWithoutContentLengthPath);
    }

    void whenPostResource()
    {
        m_requestBodySent = nx::utils::generateRandomName(16 * 1024);

        auto client = prepareHttpClient();
        ASSERT_TRUE(client->doPost(requestUrl(kResourcePath), "text/plain", m_requestBodySent));
    }

    void whenDeleteResource()
    {
        auto client = prepareHttpClient();
        ASSERT_TRUE(client->doDelete(requestUrl(kResourcePath)));
    }

    void whenSendRequestWithIncompleteBody()
    {
        m_requestBodySent = nx::utils::generateRandomName(16*1024);

        auto client = prepareHttpClient();
        ASSERT_TRUE(client->doPost(
            requestUrl(kSaveStreamingRequestBodyPath),
            std::make_unique<IncompleteBodySource>(
                "application/octet-stream",
                m_requestBodySent)));
    }

    void thenTheResourceIsDownloaded()
    {
        ASSERT_EQ(*m_resourceStorage.get(m_lastRequestedResourcePath), m_requestBodyReceived);
    }

    void thenTheResourceIsUploaded()
    {
        ASSERT_EQ(m_requestBodySent, *m_resourceStorage.get(kResourcePath));
    }

    void thenTheResourceIsDeleted()
    {
        ASSERT_FALSE(m_resourceStorage.get(kResourcePath));
    }

    void thenTheRequestBodySentIsDeliveredToTheTarget()
    {
        while (requestBodyReceived() != requestBodySent())
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        m_requestBodyReceived.clear();
    }

    void thenConnectionIsReused()
    {
        EXPECT_EQ(1, m_socketCreationsCount);
        EXPECT_EQ(1, m_socketReusesCount);
    }

    void thenConnectionIsNotReused()
    {
        EXPECT_EQ(2, m_socketCreationsCount);
        EXPECT_EQ(0, m_socketReusesCount);
    }

    TestHttpServer& targetServer()
    {
        return *m_targetServer;
    }

    nx::Url requestUrl(const std::string& path)
    {
        return url::Builder()
            .setScheme(kUrlSchemeName)
            .setEndpoint(m_targetServer->serverAddress())
            .setPath(path);
    }

    std::unique_ptr<HttpClient> prepareHttpClient()
    {
        auto client = std::make_unique<HttpClient>(ssl::kAcceptAnyCertificate);
        client->setResponseReadTimeout(kNoTimeout);
        client->setProxyVia(m_proxyServer->serverAddress(),
            /*isSecure*/ false, nx::network::ssl::kAcceptAnyCertificate);
        if (m_credentials)
            client->setCredentials(*m_credentials);
        return client;
    }

    void enableAuthenticationOnTarget()
    {
        m_credentials = Credentials(
            nx::utils::generateRandomName(7),
            PasswordAuthToken(nx::utils::generateRandomName(7)));

        m_targetServer->enableAuthentication(".*");
        m_targetServer->registerUserCredentials(*m_credentials);
    }

    void restartTargetServer()
    {
        auto addr = m_targetServer->serverAddress();
        m_targetServer.reset();
        startTargetServer(addr);
    }

private:
    AuditedResourceStorage m_resourceStorage;
    nx::Mutex m_mutex;
    nx::Buffer m_requestBodyReceived;
    nx::Buffer m_requestBodySent;
    std::optional<Credentials> m_credentials;
    std::string m_lastRequestedResourcePath;
    std::unique_ptr<TestHttpServer> m_proxyServer;
    std::unique_ptr<TestHttpServer> m_targetServer;
    nx::Mutex m_activeSocketsMutex;
    std::set<AbstractStreamSocket*> m_activeSockets;
    unsigned int m_socketReusesCount;
    unsigned int m_socketCreationsCount;

    void startTargetServer(const SocketAddress& endpoint = SocketAddress::anyPrivateAddress)
    {
        m_targetServer = std::make_unique<TestHttpServer>();
        m_targetServer->registerRequestProcessorFunc(
            kSaveStreamingRequestBodyPath,
            [this](auto&&... args) { saveStreamingRequestBody(std::forward<decltype(args)>(args)...); },
            Method::post,
            MessageBodyDeliveryType::stream);

        m_targetServer->registerRequestProcessorFunc(
            kResourceWithoutContentLengthPath,
            [this](auto&&... args)
            {
                sendResourceWithoutContentLength(std::forward<decltype(args)>(args)...);
            },
            Method::get);

        m_resourceStorage.setAuditFunc(
            [this](const RequestContext& requestContext)
            {
                registerSocket(requestContext.conn.lock()->socket().get());
            });

        m_resourceStorage.registerHttpHandlers(
            &m_targetServer->httpMessageDispatcher(),
            "/");

        m_resourceStorage.save(kResourcePath, nx::utils::generateRandomName(4 * 1024));

        m_resourceStorage.save(
            kResourceWithoutContentLengthPath,
            nx::utils::generateRandomName(4*1024));

        ASSERT_TRUE(m_targetServer->bindAndListen(endpoint));
    }

    void startProxyServer()
    {
        m_proxyServer = std::make_unique<TestHttpServer>();
        m_proxyServer->registerRequestProcessor<ProxyHandler>(kAnyPath);

        ASSERT_TRUE(m_proxyServer->bindAndListen());
    }

    void registerSocket(AbstractStreamSocket* sock)
    {
        NX_MUTEX_LOCKER lk(&m_activeSocketsMutex);
        auto result = m_activeSockets.insert(sock);
        if (result.second)
        {
            sock->setBeforeDestroyCallback(
                [this, sock]
                {
                    NX_MUTEX_LOCKER lk(&m_activeSocketsMutex);
                    m_activeSockets.erase(sock);
                });
            ++m_socketCreationsCount;
        }
        else
        {
            ++m_socketReusesCount;
        }
    }

    void saveStreamingRequestBody(
        RequestContext requestContext,
        RequestProcessedHandler handler)
    {
        saveBody(std::move(requestContext.body));

        handler(StatusCode::ok);

        registerSocket(requestContext.conn.lock()->socket().get());
    }

    void sendResourceWithoutContentLength(
        RequestContext requestContext,
        RequestProcessedHandler handler)
    {
        const auto resource = m_resourceStorage.get(
            requestContext.request.requestLine.url.path().toStdString());
        if (!resource)
            return handler(StatusCode::notFound);

        RequestResult result(StatusCode::ok);
        result.body = std::make_unique<BodyWithoutContentLengthSource>("text/plain", *resource);

        handler(std::move(result));

        registerSocket(requestContext.conn.lock()->socket().get());
    }

    void saveBody(std::unique_ptr<AbstractMsgBodySourceWithCache> body)
    {
        auto bodyPtr = body.get();
        bodyPtr->readAsync(
            [this, body = std::move(body)](
                SystemError::ErrorCode resultCode, nx::Buffer data) mutable
            {
                auto bodyLocal = std::move(body);

                NX_MUTEX_LOCKER lock(&m_mutex);

                if (resultCode == SystemError::noError && data.size() > 0)
                    saveBody(std::move(bodyLocal));
                m_requestBodyReceived += std::move(data);
            });
    }

    nx::Buffer requestBodyReceived()
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        return m_requestBodyReceived;
    }


    nx::Buffer requestBodySent()
    {
        return m_requestBodySent;
    }

    void downloadResource(const char* resourcePath)
    {
        auto client = prepareHttpClient();
        ASSERT_TRUE(client->doGet(requestUrl(resourcePath)));
        if (auto body = client->fetchEntireMessageBody())
            m_requestBodyReceived = std::move(*body);

        m_lastRequestedResourcePath = resourcePath;
    }
};

TEST_F(HttpProxy, target_response_with_body_is_proxied)
{
    whenRequestResource();
    thenTheResourceIsDownloaded();
}

TEST_F(HttpProxy, request_with_body_is_proxied)
{
    whenPostResource();
    thenTheResourceIsUploaded();
}

TEST_F(HttpProxy, request_without_body_is_proxied)
{
    whenDeleteResource();
    thenTheResourceIsDeleted();
}

TEST_F(HttpProxy, request_body_is_streamed_to_the_target)
{
    whenSendRequestWithIncompleteBody();
    thenTheRequestBodySentIsDeliveredToTheTarget();
}

TEST_F(HttpProxy, client_connection_is_closed_by_proxy_to_signal_eof)
{
    whenRequestResourceWithoutContentLength();
    thenTheResourceIsDownloaded();
}

//-------------------------------------------------------------------------------------------------

static constexpr char kUpgradeConnectionPath[] = "/connection-upgrade";
static constexpr char kUpgradeProtocol[] = "TEST/0.1";

class HttpProxyConnectionUpgrade:
    public HttpProxy
{
    using base_type = HttpProxy;

protected:
    virtual void SetUp() override
    {
        base_type::SetUp();

        targetServer().registerRequestProcessor(
            kUpgradeConnectionPath,
            [this]()
            {
                return std::make_unique<handler::CreateTunnelHandler>(
                    kUpgradeProtocol,
                    [this](auto&&... args) { saveServerTunnel(std::forward<decltype(args)>(args)...); });
            });
    }

    void givenUpgradedConnection()
    {
        whenUpgradeConnection();

        thenRequestIsDeliveredToTheTargetServer();
        thenUpgradeSucceeded();
    }

    void whenUpgradeConnection()
    {
        auto httpClient = prepareHttpClient();
        ASSERT_TRUE(httpClient->doUpgrade(requestUrl(kUpgradeConnectionPath), kUpgradeProtocol));
        m_clientTunnels.push(httpClient->takeSocket());
    }

    void thenRequestIsDeliveredToTheTargetServer()
    {
        m_serverConnection = m_serverTunnels.pop();
        ASSERT_NE(nullptr, m_serverConnection);
    }

    void thenUpgradeSucceeded()
    {
        m_clientConnection = m_clientTunnels.pop();
        ASSERT_NE(nullptr, m_clientConnection);
    }

    void whenUploadSomeData()
    {
        m_uploadedData = nx::utils::generateRandomName(16 * 1024);

        ASSERT_EQ(
            m_uploadedData.size(),
            m_clientConnection->send(m_uploadedData.data(), m_uploadedData.size()));
    }

    void whenPushingSomeDataFromServer()
    {
        m_dataPushedByServer = nx::utils::generateRandomName(16 * 1024);

        ASSERT_EQ(
            m_dataPushedByServer.size(),
            m_serverConnection->send(m_dataPushedByServer.data(), m_dataPushedByServer.size()));
    }

    void thenUploadedDataIsReceivedByServer()
    {
        assertConnectionReceivedData(m_serverConnection.get(), m_uploadedData);
    }

    void thenDataIsDownloadedByClient()
    {
        assertConnectionReceivedData(m_clientConnection.get(), m_dataPushedByServer);
    }

    void assertUploadingDataWorks()
    {
        whenUploadSomeData();
        thenUploadedDataIsReceivedByServer();
    }

    void assertDownloadingDataWorks()
    {
        whenPushingSomeDataFromServer();
        thenDataIsDownloadedByClient();
    }

private:
    nx::utils::SyncQueue<std::unique_ptr<AbstractStreamSocket>> m_clientTunnels;
    std::unique_ptr<AbstractStreamSocket> m_clientConnection;
    nx::utils::SyncQueue<std::unique_ptr<AbstractStreamSocket>> m_serverTunnels;
    std::unique_ptr<AbstractStreamSocket> m_serverConnection;
    nx::Buffer m_uploadedData;
    nx::Buffer m_dataPushedByServer;

    void saveServerTunnel(
        std::unique_ptr<AbstractStreamSocket> connection,
        RequestContext)
    {
        if (connection)
            connection->setNonBlockingMode(false);
        m_serverTunnels.push(std::move(connection));
    }

    void assertConnectionReceivedData(
        AbstractCommunicatingSocket* connection,
        const nx::Buffer& expected)
    {
        nx::Buffer buf;
        buf.resize(expected.size());

        ASSERT_EQ(buf.size(), connection->recv(buf.data(), buf.size(), MSG_WAITALL));
        ASSERT_EQ(expected, buf);
    }
};

TEST_F(HttpProxyConnectionUpgrade, upgrade_messages_are_forwarded)
{
    whenUpgradeConnection();

    thenRequestIsDeliveredToTheTargetServer();
    thenUpgradeSucceeded();
}

TEST_F(HttpProxyConnectionUpgrade, upgraded_connection_traffic_is_proxied_in_both_directions)
{
    givenUpgradedConnection();

    assertUploadingDataWorks();
    assertDownloadingDataWorks();
}

TEST_F(HttpProxyConnectionUpgrade, upgrade_with_authentication_works)
{
    enableAuthenticationOnTarget();

    givenUpgradedConnection();

    assertUploadingDataWorks();
    assertDownloadingDataWorks();
}

//-------------------------------------------------------------------------------------------------

class HttpProxyConnectionCache: public HttpProxy
{
    using base_type = HttpProxy;

protected:
    virtual void SetUp() override
    {
        base_type::SetUp();
        SocketGlobals::httpGlobalContext().connectionCache = nx::network::ConnectionCache();
    }

    virtual void TearDown() override
    {
        base_type::TearDown();
        SocketGlobals::httpGlobalContext().connectionCache = nx::network::ConnectionCache();
    }

    void whenGetFromSameDestinationTwiceInSequence()
    {
        whenRequestResource();
        thenTheResourceIsDownloaded();
        whenRequestResource();
        thenTheResourceIsDownloaded();
    }

    void whenPostToSameDestinationTwiceInSequence()
    {
        whenPostResource();
        thenTheResourceIsUploaded();
        whenPostResource();
        thenTheResourceIsUploaded();
    }

    void whenDeleteFromSameDestinationTwiceInSequence()
    {
        whenDeleteResource();
        thenTheResourceIsDeleted();
        whenDeleteResource();
        thenTheResourceIsDeleted();
    }
};

TEST_F(HttpProxyConnectionCache,
    connection_to_the_proxy_target_after_response_with_body_is_reused)
{
    whenGetFromSameDestinationTwiceInSequence();
    thenConnectionIsReused();
}

TEST_F(HttpProxyConnectionCache,
    connection_to_the_proxy_target_after_request_with_body_is_reused)
{
    whenPostToSameDestinationTwiceInSequence();
    thenConnectionIsReused();
}

TEST_F(HttpProxyConnectionCache,
    connection_to_the_proxy_target_after_request_without_body_is_reused)
{
    whenDeleteFromSameDestinationTwiceInSequence();
    thenConnectionIsReused();
}

TEST_F(HttpProxyConnectionCache,
    connection_to_the_proxy_target_after_closing_by_it_is_not_reused)
{
    whenRequestResourceWithoutContentLength();
    thenTheResourceIsDownloaded();
    whenRequestResourceWithoutContentLength();
    thenTheResourceIsDownloaded();
    thenConnectionIsNotReused();
}

TEST_F(HttpProxyConnectionCache,
    cached_connection_to_the_proxy_target_may_close_unexpectedly)
{
    whenRequestResource();
    thenTheResourceIsDownloaded();
    restartTargetServer();
    whenRequestResource();
    thenTheResourceIsDownloaded();
    thenConnectionIsNotReused();
}

TEST_F(HttpProxyConnectionCache, connection_to_the_proxy_target_is_not_reused_after_expiration)
{
    nx::utils::test::ScopedSyntheticMonotonicTime scopedSyntheticMonotonicTime;
    whenRequestResource();
    thenTheResourceIsDownloaded();
    // Adding a connection to the cache is an asynchronous operation. Thus we need to wait for
    // its completion before shifting the time.
    while (SocketGlobals::httpGlobalContext().connectionCache.size() != 1)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    scopedSyntheticMonotonicTime.applyRelativeShift(std::chrono::minutes(2));
    whenRequestResource();
    thenTheResourceIsDownloaded();
    thenConnectionIsNotReused();
}

//-------------------------------------------------------------------------------------------------
// Retrying a request after a reused (keep-alive) target connection is closed by the target.
//
// A real target, for example a mediaserver behind the traffic relay, closes an idle keep-alive
// connection when its own idle timer fires. If the proxy takes that connection from
// ConnectionCache and sends a request on it at the same moment, the request hits a closed
// connection and the target never answers it. These tests reproduce that race on purpose with a
// scripted target that closes a connection when a chosen request arrives on it.

/**
 * What the scripted target does when a complete request arrives on a connection.
 */
enum class TargetAction
{
    /** Sends a complete 200 response and keeps the connection open (keep-alive). */
    respond,
    /** Closes the connection without sending anything. */
    closeWithoutResponse,
    /** Sends the first bytes of a status line, then closes the connection. */
    closeAfterPartialResponse,
};

/** How the scripted target's TargetAction::respond response looks. */
struct TargetResponseOptions
{
    /**
     * When set, the response carries "Keep-Alive: timeout=N", the way the VMS mediaserver
     * announces how long it keeps an idle connection open.
     */
    std::optional<int> keepAliveTimeoutSeconds;

    /** Size of the response body in bytes. */
    std::size_t bodySize = 2;
};

/**
 * A raw TCP server that speaks just enough HTTP/1.1 to serve the proxy. The test decides, per
 * request, how it is handled. Connections are served one at a time on a single thread, which is
 * enough here: the proxy only opens a new connection after the previous one has been closed.
 */
class ScriptedHttpTarget: public nx::network::test::SynchronousStreamSocketServer
{
public:
    /**
     * @param script Called for every complete request, with the 1-based number of the
     *     connection (in accept order) and the 1-based number of the request on that connection.
     */
    using Script = std::function<TargetAction(int connectionNumber, int requestNumber)>;

    explicit ScriptedHttpTarget(Script script, TargetResponseOptions responseOptions = {}):
        m_script(std::move(script)),
        m_response(buildResponse(responseOptions))
    {
    }

    ~ScriptedHttpTarget() override { stop(); }

    int connectionsAccepted() const { return m_connectionsAccepted; }

protected:
    virtual void processConnection(AbstractStreamSocket* connection) override
    {
        const auto connectionNumber = ++m_connectionsAccepted;
        int requestNumber = 0;

        // A short receive timeout lets the loop notice isStopped() while the connection is idle.
        if (!connection->setRecvTimeout(std::chrono::milliseconds(10)))
            return;

        std::string received;
        std::array<char, 16 * 1024> readBuffer;
        while (!isStopped())
        {
            const auto bytesRead =
                connection->recv(readBuffer.data(), (unsigned int) readBuffer.size(), 0);
            if (bytesRead == 0)
                return; //< The proxy closed the connection.
            if (bytesRead < 0)
            {
                if (socketCannotRecoverFromError(SystemError::getLastOSErrorCode()))
                    return;
                continue; //< Receive timeout.
            }
            received.append(readBuffer.data(), bytesRead);

            while (auto requestSize = completeRequestSize(received))
            {
                received.erase(0, *requestSize);
                switch (m_script(connectionNumber, ++requestNumber))
                {
                    case TargetAction::respond:
                        if (!sendAll(connection, m_response))
                            return;
                        break;
                    case TargetAction::closeWithoutResponse:
                        return; //< The caller destroys the socket, which closes it.
                    case TargetAction::closeAfterPartialResponse:
                        sendAll(connection, "HTTP/1.1 200");
                        return;
                }
            }
        }
    }

private:
    Script m_script;
    const std::string m_response;
    std::atomic<int> m_connectionsAccepted{0};

    /**
     * @return Size of the first complete request (headers plus Content-Length body) in data, or
     *     nullopt if it has not been fully received yet.
     */
    static std::optional<std::size_t> completeRequestSize(const std::string& data)
    {
        const auto headersEnd = data.find("\r\n\r\n");
        if (headersEnd == std::string::npos)
            return std::nullopt;

        auto headers = data.substr(0, headersEnd);
        std::transform(headers.begin(),
            headers.end(),
            headers.begin(),
            [](unsigned char c) { return (char) std::tolower(c); });

        std::size_t bodySize = 0;
        static constexpr std::string_view kContentLength = "\r\ncontent-length:";
        if (const auto pos = headers.find(kContentLength); pos != std::string::npos)
            bodySize = std::stoul(headers.substr(pos + kContentLength.size()));

        const std::size_t requestSize = headersEnd + 4 + bodySize;
        if (data.size() < requestSize)
            return std::nullopt;
        return requestSize;
    }

    static std::string buildResponse(const TargetResponseOptions& options)
    {
        std::string response =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/plain\r\n"
            "Content-Length: "
            + std::to_string(options.bodySize) + "\r\n";
        if (options.keepAliveTimeoutSeconds)
        {
            response += "Connection: Keep-Alive\r\n";
            response +=
                "Keep-Alive: timeout=" + std::to_string(*options.keepAliveTimeoutSeconds) + "\r\n";
        }
        response += "\r\n";
        response += std::string(options.bodySize, 'x');
        return response;
    }

    static bool sendAll(AbstractStreamSocket* connection, std::string_view data)
    {
        return connection->send(data.data(), (unsigned int) data.size()) == (int) data.size();
    }
};

class HttpProxyReusedConnectionRetry: public ::testing::Test
{
protected:
    virtual void SetUp() override
    {
        SocketGlobals::httpGlobalContext().connectionCache = nx::network::ConnectionCache();

        m_proxyServer = std::make_unique<TestHttpServer>();
        m_proxyServer->registerRequestProcessor<ProxyHandler>(kAnyPath);
        ASSERT_TRUE(m_proxyServer->bindAndListen());
    }

    virtual void TearDown() override
    {
        m_proxyServer.reset();
        if (m_target)
            m_target->stop();
        m_target.reset();
        SocketGlobals::httpGlobalContext().connectionCache = nx::network::ConnectionCache();
    }

    void givenTarget(ScriptedHttpTarget::Script script, TargetResponseOptions responseOptions = {})
    {
        m_target =
            std::make_unique<ScriptedHttpTarget>(std::move(script), std::move(responseOptions));
        ASSERT_TRUE(m_target->bindAndListen(SocketAddress::anyPrivateAddressV4));
        m_target->start();
    }

    /**
     * Sends a request through the proxy and waits until the proxy has put its connection to the
     * target into ConnectionCache. Putting it there is asynchronous, so without the wait the
     * next request could miss the cache and open a new connection.
     */
    void givenTargetConnectionCachedAfter(const std::string& method)
    {
        ASSERT_EQ(StatusCode::ok, sendThroughProxy(method));
        while (SocketGlobals::httpGlobalContext().connectionCache.size() != 1)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    StatusCode::Value sendThroughProxy(const std::string& method)
    {
        HttpClient client(ssl::kAcceptAnyCertificate);
        client.setProxyVia(m_proxyServer->serverAddress(),
            /*isSecure*/ false,
            ssl::kAcceptAnyCertificate);

        const nx::Url url =
            url::Builder()
                .setScheme(kUrlSchemeName)
                .setEndpoint(m_target->endpoint())
                .setPath("/resource");

        bool requestCompleted = false;
        if (method == Method::post)
            requestCompleted = client.doPost(url, "text/plain", "request body");
        else if (method == Method::delete_)
            requestCompleted = client.doDelete(url);
        else
            requestCompleted = client.doGet(url);

        if (!requestCompleted || !client.response())
            return StatusCode::undefined;

        // Reading the whole body lets the proxy finish the response. With a streamed body the
        // proxy returns its target connection to ConnectionCache only after that.
        client.fetchEntireMessageBody();
        return (StatusCode::Value) client.response()->statusLine.statusCode;
    }

    int targetConnectionsAccepted() const { return m_target->connectionsAccepted(); }

private:
    std::unique_ptr<TestHttpServer> m_proxyServer;
    std::unique_ptr<ScriptedHttpTarget> m_target;
};

TEST_F(HttpProxyReusedConnectionRetry,
    get_on_reused_connection_closed_before_response_is_retried_on_new_connection)
{
    // Connection 1 serves the first request, then closes when the second one arrives on it.
    givenTarget(
        [](int connectionNumber, int requestNumber)
        {
            return connectionNumber == 1 && requestNumber == 2
                ? TargetAction::closeWithoutResponse
                : TargetAction::respond;
        });
    givenTargetConnectionCachedAfter(std::string(Method::get));

    ASSERT_EQ(StatusCode::ok, sendThroughProxy(std::string(Method::get)));
    ASSERT_EQ(2, targetConnectionsAccepted());
}

TEST_F(HttpProxyReusedConnectionRetry,
    delete_on_reused_connection_closed_before_response_is_retried_on_new_connection)
{
    // DELETE is idempotent (RFC 9110, section 9.2.2) and has no body, so it is retried too.
    givenTarget(
        [](int connectionNumber, int requestNumber)
        {
            return connectionNumber == 1 && requestNumber == 2
                ? TargetAction::closeWithoutResponse
                : TargetAction::respond;
        });
    givenTargetConnectionCachedAfter(std::string(Method::delete_));

    ASSERT_EQ(StatusCode::ok, sendThroughProxy(std::string(Method::delete_)));
    ASSERT_EQ(2, targetConnectionsAccepted());
}

TEST_F(HttpProxyReusedConnectionRetry,
    post_on_reused_connection_closed_before_response_is_not_retried)
{
    givenTarget(
        [](int connectionNumber, int requestNumber)
        {
            return connectionNumber == 1 && requestNumber == 2
                ? TargetAction::closeWithoutResponse
                : TargetAction::respond;
        });
    givenTargetConnectionCachedAfter(std::string(Method::post));

    ASSERT_EQ(StatusCode::serviceUnavailable, sendThroughProxy(std::string(Method::post)));
    ASSERT_EQ(1, targetConnectionsAccepted());
}

TEST_F(HttpProxyReusedConnectionRetry,
    get_on_reused_connection_closed_after_partial_response_is_not_retried)
{
    givenTarget(
        [](int connectionNumber, int requestNumber)
        {
            return connectionNumber == 1 && requestNumber == 2
                ? TargetAction::closeAfterPartialResponse
                : TargetAction::respond;
        });
    givenTargetConnectionCachedAfter(std::string(Method::get));

    ASSERT_EQ(StatusCode::serviceUnavailable, sendThroughProxy(std::string(Method::get)));
    ASSERT_EQ(1, targetConnectionsAccepted());
}

TEST_F(HttpProxyReusedConnectionRetry, get_is_retried_at_most_once)
{
    // Connection 1 serves only the first request. Every later connection is closed as soon as
    // a request arrives, so the retry fails too and must not be followed by another one.
    givenTarget(
        [](int connectionNumber, int requestNumber)
        {
            return connectionNumber == 1 && requestNumber == 1
                ? TargetAction::respond
                : TargetAction::closeWithoutResponse;
        });
    givenTargetConnectionCachedAfter(std::string(Method::get));

    ASSERT_EQ(StatusCode::serviceUnavailable, sendThroughProxy(std::string(Method::get)));
    ASSERT_EQ(2, targetConnectionsAccepted());
}

//-------------------------------------------------------------------------------------------------
// Idle deadline from the target's "Keep-Alive: timeout=N" header.
//
// The proxy stops reusing a cached connection a margin before the timeout the target advertised,
// so its request never races with the target closing the connection. Time is synthetic in most
// of these tests: with time frozen, the measured round trip is 0 and the margin is the fixed
// 0.5 s safety value, so "timeout=5" gives a deadline 4.5 s after the response.

static TargetAction alwaysRespond(int /*connectionNumber*/, int /*requestNumber*/)
{
    return TargetAction::respond;
}

TEST_F(HttpProxyReusedConnectionRetry, connection_is_reused_before_target_keep_alive_deadline)
{
    nx::utils::test::ScopedSyntheticMonotonicTime syntheticTime;
    givenTarget(&alwaysRespond, {.keepAliveTimeoutSeconds = 5});
    givenTargetConnectionCachedAfter(std::string(Method::get));

    syntheticTime.applyRelativeShift(std::chrono::seconds(3));

    ASSERT_EQ(StatusCode::ok, sendThroughProxy(std::string(Method::get)));
    ASSERT_EQ(1, targetConnectionsAccepted());
}

TEST_F(HttpProxyReusedConnectionRetry, connection_is_not_reused_after_target_keep_alive_deadline)
{
    nx::utils::test::ScopedSyntheticMonotonicTime syntheticTime;
    givenTarget(&alwaysRespond, {.keepAliveTimeoutSeconds = 5});
    givenTargetConnectionCachedAfter(std::string(Method::get));

    // Past the 4.5 s deadline, but before the target's own 5 s timeout: the target would still
    // accept a request here, yet the proxy must already treat the connection as unusable.
    syntheticTime.applyRelativeShift(std::chrono::milliseconds(4600));

    ASSERT_EQ(StatusCode::ok, sendThroughProxy(std::string(Method::get)));
    ASSERT_EQ(2, targetConnectionsAccepted());
}

TEST_F(
    HttpProxyReusedConnectionRetry, connection_without_keep_alive_timeout_keeps_default_expiration)
{
    nx::utils::test::ScopedSyntheticMonotonicTime syntheticTime;
    givenTarget(&alwaysRespond);
    givenTargetConnectionCachedAfter(std::string(Method::get));

    syntheticTime.applyRelativeShift(std::chrono::milliseconds(4600));

    ASSERT_EQ(StatusCode::ok, sendThroughProxy(std::string(Method::get)));
    ASSERT_EQ(1, targetConnectionsAccepted());
}

TEST_F(HttpProxyReusedConnectionRetry,
    connection_after_large_body_with_keep_alive_timeout_is_not_cached)
{
    // With a body larger than the socket buffers, the target's idle timer starts while much of
    // the body is still on its way, so the proxy cannot tell how much of the timeout is left.
    givenTarget(&alwaysRespond, {.keepAliveTimeoutSeconds = 5, .bodySize = 256 * 1024});

    ASSERT_EQ(StatusCode::ok, sendThroughProxy(std::string(Method::get)));
    // Putting a connection into the cache is asynchronous. Give it time to happen, if it
    // wrongly were to.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    ASSERT_EQ(0U, SocketGlobals::httpGlobalContext().connectionCache.size());

    ASSERT_EQ(StatusCode::ok, sendThroughProxy(std::string(Method::get)));
    ASSERT_EQ(2, targetConnectionsAccepted());
}

} // namespace nx::network::http::server::proxy::test
