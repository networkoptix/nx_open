// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <atomic>
#include <map>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <nx/network/http/auth_tools.h>
#include <nx/network/http/http_types.h>
#include <nx/network/rtsp/http_tunnel.h>
#include <nx/network/ssl/context.h>
#include <nx/network/ssl/ssl_stream_socket.h>
#include <nx/network/system_socket.h>
#include <nx/utils/thread/mutex.h>
#include <nx/utils/thread/wait_condition.h>

namespace nx::network::rtsp::test {

using namespace std::chrono_literals;

/** No test waits for it to expire. */
static constexpr auto kTimeout = 5s;
static const http::PasswordCredentials kCredentials("user", "password");

/** Blocking tunnel server: echoes the decoded POST body over the GET with the same cookie. */
class TunnelServer
{
public:
    std::atomic<bool> requireDigest = false;
    std::optional<http::StatusCode::Value> getStatus; //< Overrides 200 OK.
    std::string getContentType{kHttpTunnelContentType}; //< Not sent if empty.
    std::optional<std::string> getContentLength;
    std::string dataAfterGetResponse; //< Sent with the GET response.
    bool closeGetWithoutResponse = false;

    TunnelServer(bool isSecure): m_isSecure(isSecure)
    {
        NX_ASSERT(m_server.bind(SocketAddress(HostAddress::localhost, 0)));
        NX_ASSERT(m_server.listen());
        m_url = nx::Url(nx::format("%1://%2/stream?x=1",
            isSecure ? http::kSecureUrlSchemeName : http::kUrlSchemeName,
            m_server.getLocalAddress()));
    }

    ~TunnelServer()
    {
        m_stopped = true;
        if (m_acceptThread.joinable())
        {
            // Wakes the blocking accept().
            TCPSocket(AF_INET).connect(m_server.getLocalAddress(), kTimeout);
            m_acceptThread.join();
        }
        {
            NX_MUTEX_LOCKER lock(&m_mutex);
            for (const auto& connection: m_connections)
                connection->shutdown();
            m_condition.wakeAll();
        }
        for (auto& thread: m_threads)
            thread.join();
    }

    void start()
    {
        if (!m_acceptThread.joinable())
            m_acceptThread = std::thread([this]() { acceptConnections(); });
    }

    const nx::Url& url() const { return m_url; }

    /** Makes the nonce of the authorizations made so far stale. */
    void renewNonce()
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        m_nonce = http::generateNonce();
    }

private:
    const bool m_isSecure;
    TCPServerSocket m_server{AF_INET};
    nx::Url m_url;
    std::atomic<bool> m_stopped = false;
    std::thread m_acceptThread;
    std::vector<std::thread> m_threads;
    nx::Mutex m_mutex;
    nx::WaitCondition m_condition;
    std::vector<std::shared_ptr<AbstractStreamSocket>> m_connections;
    std::map<std::string, std::shared_ptr<AbstractStreamSocket>> m_getConnections;
    std::string m_nonce = http::generateNonce();

    void acceptConnections()
    {
        while (std::unique_ptr<AbstractStreamSocket> accepted = m_server.accept())
        {
            if (m_stopped)
                return;
            if (m_isSecure)
            {
                accepted = std::make_unique<ssl::ServerSideStreamSocket>(
                    ssl::Context::instance(), std::move(accepted));
            }
            std::shared_ptr<AbstractStreamSocket> connection = std::move(accepted);
            connection->setNonBlockingMode(false);
            connection->setRecvTimeout(kTimeout);
            connection->setSendTimeout(kTimeout);

            NX_MUTEX_LOCKER lock(&m_mutex);
            m_connections.push_back(connection);
            m_threads.emplace_back([this, connection]() { serve(connection); });
        }
    }

    static std::optional<http::Request> readRequest(
        AbstractStreamSocket* connection, std::string* buffer)
    {
        for (;;)
        {
            if (const auto end = buffer->find("\r\n\r\n"); end != std::string::npos)
            {
                http::Request request;
                if (!request.parse(std::string_view(buffer->data(), end + 4)))
                    return std::nullopt;
                buffer->erase(0, end + 4);
                return request;
            }

            char data[1024];
            const int bytesRead = connection->recv(data, sizeof(data), 0);
            if (bytesRead <= 0)
                return std::nullopt;
            buffer->append(data, bytesRead);
        }
    }

    static void sendAll(AbstractStreamSocket* connection, std::string_view data)
    {
        for (std::size_t sent = 0; sent < data.size();)
        {
            const int result = connection->send(data.data() + sent, data.size() - sent);
            if (result <= 0)
                return;
            sent += (std::size_t) result;
        }
    }

    static std::string response(http::StatusCode::Value status, http::HttpHeaders headers)
    {
        http::Response response;
        response.statusLine.version = http::http_1_1;
        response.statusLine.statusCode = status;
        response.statusLine.reasonPhrase = http::StatusCode::toString(status);
        response.headers = std::move(headers);
        return response.toString();
    }

    std::string nonce()
    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        return m_nonce;
    }

    bool isAuthorized(const http::Request& request)
    {
        const auto value = http::getHeaderValue(request.headers, http::header::kAuthorization);
        if (value.empty())
            return !requireDigest;
        http::header::DigestAuthorization authorization;
        return authorization.parse(value) && authorization.digest->params["nonce"] == nonce()
            && http::validateAuthorization(
                request.requestLine.method, kCredentials, authorization);
    }

    void serve(std::shared_ptr<AbstractStreamSocket> connection)
    {
        std::string buffer;
        while (const auto request = readRequest(connection.get(), &buffer))
        {
            const auto cookie =
                http::getHeaderValue(request->headers, kHttpTunnelSessionCookieHeader);
            if (request->requestLine.method == http::Method::post)
            {
                // The echo proves the POST authorization.
                if (isAuthorized(*request))
                    echoPostBody(connection.get(), cookie, std::move(buffer));
                return;
            }

            if (closeGetWithoutResponse)
            {
                connection->shutdown();
                return;
            }

            if (requireDigest && !isAuthorized(*request))
            {
                sendAll(connection.get(),
                    response(http::StatusCode::unauthorized,
                        {{"WWW-Authenticate",
                             http::generateWwwAuthenticateDigestHeader(nonce(), "test")
                                 .serialized()
                                 .toStdString()},
                            {http::header::kContentLength, "0"}}));
                continue; //< The client retries with the authorization.
            }

            http::HttpHeaders headers;
            if (!getContentType.empty())
                headers.emplace(http::header::kContentType, getContentType);
            if (getContentLength)
                headers.emplace(http::header::kContentLength, *getContentLength);
            else if (getStatus)
                headers.emplace(http::header::kContentLength, "0");
            sendAll(connection.get(),
                response(getStatus.value_or(http::StatusCode::ok), std::move(headers))
                    + dataAfterGetResponse);

            NX_MUTEX_LOCKER lock(&m_mutex);
            m_getConnections[cookie] = connection;
            m_condition.wakeAll();
            return;
        }
    }

    void echoPostBody(
        AbstractStreamSocket* connection, const std::string& cookie, std::string encoded)
    {
        std::shared_ptr<AbstractStreamSocket> getConnection;
        {
            NX_MUTEX_LOCKER lock(&m_mutex);
            while (!m_stopped && !m_getConnections.contains(cookie))
                m_condition.wait(&m_mutex);
            if (m_stopped)
                return;
            getConnection = m_getConnections[cookie];
        }

        for (;;)
        {
            const auto completeSize = encoded.size() - encoded.size() % 4;
            if (completeSize > 0)
            {
                sendAll(getConnection.get(),
                    nx::Buffer::fromBase64(std::string_view(encoded.data(), completeSize)));
                encoded.erase(0, completeSize);
            }

            char data[1024];
            const int bytesRead = connection->recv(data, sizeof(data), 0);
            if (bytesRead <= 0)
                return;
            encoded.append(data, bytesRead);
        }
    }
};

class HttpTunnel: public ::testing::Test
{
protected:
    std::unique_ptr<TunnelServer> server;
    std::expected<std::unique_ptr<AbstractStreamSocket>, HttpTunnelError> tunnel;

    void givenServer(bool isSecure = false) { server = std::make_unique<TunnelServer>(isSecure); }

    void whenOpenTunnel(const http::Credentials& credentials = kCredentials)
    {
        server->start();
        tunnel = openHttpTunnel(
            server->url(), credentials, ssl::kAcceptAnyCertificate, kTimeout, kTimeout);
    }

    std::string receive(std::size_t size)
    {
        // A TLS socket may return less than requested even with MSG_WAITALL.
        std::string data(size, '\0');
        std::size_t received = 0;
        while (received < size)
        {
            const int bytesRead =
                (*tunnel)->recv(data.data() + received, size - received, MSG_WAITALL);
            if (bytesRead <= 0)
                break;
            received += (std::size_t) bytesRead;
        }
        data.resize(received);
        return data;
    }

    void thenRequestIsEchoed()
    {
        ASSERT_TRUE(tunnel);
        const std::string request = "OPTIONS rtsp://localhost/stream RTSP/1.0\r\nCSeq: 1\r\n\r\n";
        ASSERT_EQ((int) request.size(), (*tunnel)->send(request.data(), request.size()));
        ASSERT_EQ(request, receive(request.size()));
    }

    void thenTunnelFails(HttpTunnelError error)
    {
        ASSERT_FALSE(tunnel);
        ASSERT_EQ(error, tunnel.error());
    }
};

TEST_F(HttpTunnel, overHttps)
{
    givenServer(/*isSecure*/ true);
    whenOpenTunnel();
    thenRequestIsEchoed();
}

TEST_F(HttpTunnel, dataReadWithGetResponseIsReceived)
{
    givenServer();
    server->dataAfterGetResponse = "RTSP/1.0 200 OK\r\n\r\n";
    whenOpenTunnel();

    ASSERT_TRUE(tunnel);
    ASSERT_EQ(server->dataAfterGetResponse, receive(server->dataAfterGetResponse.size()));
    thenRequestIsEchoed();
}

TEST_F(HttpTunnel, digestAuthorizationOfBothConnections)
{
    givenServer();
    server->requireDigest = true;
    whenOpenTunnel();
    thenRequestIsEchoed();

    // The second tunnel is authorized on a new challenge as well.
    whenOpenTunnel();
    thenRequestIsEchoed();
}

TEST_F(HttpTunnel, postIsNotAuthorizedWithStaleCachedNonce)
{
    givenServer();
    server->requireDigest = true;
    whenOpenTunnel(); //< Caches the nonce.
    thenRequestIsEchoed();

    server->requireDigest = false;
    server->renewNonce();
    whenOpenTunnel();
    thenRequestIsEchoed();
}

TEST_F(HttpTunnel, wrongCredentialsAreReported)
{
    givenServer();
    server->requireDigest = true;
    whenOpenTunnel(http::PasswordCredentials("user", "wrong"));
    thenTunnelFails(HttpTunnelError::unauthorized);
}

TEST_F(HttpTunnel, rejectedGetIsReported)
{
    givenServer();
    server->getStatus = http::StatusCode::notFound;
    whenOpenTunnel();
    thenTunnelFails(HttpTunnelError::notSupported);
}

TEST_F(HttpTunnel, getOfAnotherContentTypeIsRejected)
{
    givenServer();
    server->getContentType = "text/html";
    whenOpenTunnel();
    thenTunnelFails(HttpTunnelError::notSupported);
}

TEST_F(HttpTunnel, getWithoutContentTypeIsAccepted)
{
    givenServer();
    server->getContentType.clear();
    whenOpenTunnel();
    thenRequestIsEchoed();
}

TEST_F(HttpTunnel, getWithoutContentTypeAndWithEmptyBodyIsAccepted)
{
    givenServer();
    server->getContentType.clear();
    server->getContentLength = "0";
    whenOpenTunnel();
    thenRequestIsEchoed();
}

TEST_F(HttpTunnel, getWithoutContentTypeAndWithBodyIsRejected)
{
    givenServer();
    server->getContentType.clear();
    server->getContentLength = "5";
    server->dataAfterGetResponse = "page!";
    whenOpenTunnel();
    thenTunnelFails(HttpTunnelError::notSupported);
}

TEST_F(HttpTunnel, connectionFailureIsReported)
{
    givenServer();
    const auto url = server->url();
    server.reset(); //< Nothing listens on the port.

    tunnel = openHttpTunnel(url, kCredentials, ssl::kAcceptAnyCertificate, kTimeout, kTimeout);
    thenTunnelFails(HttpTunnelError::unreachable);
}

TEST_F(HttpTunnel, failureAfterAcceptedConnectionIsReported)
{
    givenServer();
    server->closeGetWithoutResponse = true;
    whenOpenTunnel();
    thenTunnelFails(HttpTunnelError::connectionLost);
}

} // namespace nx::network::rtsp::test
