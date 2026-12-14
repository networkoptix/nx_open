// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <memory>

#include <gtest/gtest.h>

#include <QtCore/QCoreApplication>
#include <QtCore/QPromise>

#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/jsapi/auth.h>
#include <nx/vms/client/core/network/certificate_cache.h>
#include <nx/vms/client/core/network/remote_connection.h>
#include <nx/vms/client/core/system_context.h>

namespace nx::vms::client::core::test {

static const QString kSessionToken = "session-token";

/**
 * The system context has no connection, as in the client which is not connected to a site, until
 * the test gives it a session.
 */
class JsApiAuthTest: public ::testing::Test
{
protected:
    JsApiAuthTest()
    {
        systemContext.reset(appContext.createSystemContext(SystemContext::Mode::unitTests));
        appContext.addSystemContext(systemContext.get());

        consent.start();
        auth = std::make_unique<jsapi::Auth>(systemContext.get(),
            [this]()
            {
                ++consentRequestCount;
                return consent.future();
            });
    }

    ~JsApiAuthTest()
    {
        auth.reset();

        // The application context destroys the Site which is removed from it.
        appContext.removeSystemContext(systemContext.release());
    }

    void givenSessionWithToken()
    {
        ConnectionInfo connectionInfo;
        connectionInfo.credentials.authToken =
            nx::network::http::BearerAuthToken(kSessionToken.toStdString());

        systemContext->setConnection(std::make_shared<RemoteConnection>(
            nx::vms::api::PeerType::desktopClient,
            nx::vms::api::ModuleInformation(),
            connectionInfo,
            /*sessionTokenExpirationTime*/ std::nullopt,
            std::make_shared<CertificateCache>(),
            Qn::SerializationFormat::json,
            /*auditId*/ nx::Uuid::createUuid(),
            systemContext.get()));
    }

    /** The consent is asked by a modal dialog, and the page is closed while the dialog is open. */
    void givenAuthDestroyedDuringConsentRequest()
    {
        auth = std::make_unique<jsapi::Auth>(systemContext.get(),
            [this]()
            {
                auth.reset();
                return QtFuture::makeReadyValueFuture(true);
            });
    }

    void whenUserAnswers(bool allowed)
    {
        consent.addResult(allowed);
        consent.finish();
        QCoreApplication::processEvents(); //< The answer may come through the event loop.
    }

    ApplicationContext appContext{
        ApplicationContext::Mode::unitTests, Qn::SerializationFormat::json};
    std::unique_ptr<SystemContext> systemContext;
    QPromise<bool> consent;
    int consentRequestCount = 0;
    std::unique_ptr<jsapi::Auth> auth;
};

TEST_F(JsApiAuthTest, sessionTokenWithoutConnectionIsEmptyAndNeedsNoConsent)
{
    const auto token = auth->sessionToken();

    ASSERT_TRUE(token.isFinished());
    EXPECT_TRUE(token.result().isEmpty());
    EXPECT_EQ(consentRequestCount, 0);
}

TEST_F(JsApiAuthTest, sessionTokenIsDeliveredOnlyAfterUserAllows)
{
    givenSessionWithToken();

    const auto token = auth->sessionToken();

    EXPECT_EQ(consentRequestCount, 1);
    EXPECT_FALSE(token.isFinished());

    whenUserAnswers(/*allowed*/ true);

    ASSERT_TRUE(token.isFinished());
    EXPECT_EQ(token.result(), kSessionToken);
}

TEST_F(JsApiAuthTest, sessionTokenIsEmptyWhenUserDenies)
{
    givenSessionWithToken();

    const auto token = auth->sessionToken();

    whenUserAnswers(/*allowed*/ false);

    ASSERT_TRUE(token.isFinished());
    EXPECT_TRUE(token.result().isEmpty());
}

TEST_F(JsApiAuthTest, sessionTokenIsEmptyWhenAuthIsDestroyedDuringConsentRequest)
{
    givenSessionWithToken();
    givenAuthDestroyedDuringConsentRequest();

    const auto token = auth->sessionToken();

    ASSERT_TRUE(token.isFinished());
    EXPECT_TRUE(token.result().isEmpty());
}

TEST_F(JsApiAuthTest, cloudTokenIsDeliveredOnlyAfterUserAnswers)
{
    const auto token = auth->cloudToken();

    EXPECT_EQ(consentRequestCount, 1);
    EXPECT_FALSE(token.isFinished());

    whenUserAnswers(/*allowed*/ true);

    EXPECT_TRUE(token.isFinished());
}

TEST_F(JsApiAuthTest, cloudTokenIsEmptyWhenAuthIsDestroyedDuringConsentRequest)
{
    givenAuthDestroyedDuringConsentRequest();

    const auto token = auth->cloudToken();

    ASSERT_TRUE(token.isFinished());
    EXPECT_TRUE(token.result().isEmpty());
}

} // namespace nx::vms::client::core::test
