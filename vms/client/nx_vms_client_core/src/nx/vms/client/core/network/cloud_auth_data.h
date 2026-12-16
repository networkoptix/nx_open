// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <expected>
#include <optional>
#include <string>

#include <QtCore/QObject>

#include <nx/network/http/auth_tools.h>

namespace nx::vms::client::core {

struct CloudAuthData
{
    // Effective credentials for cloud connection. Username and password / access token.
    nx::network::http::Credentials credentials;
    // Long-term OAuth refresh token.
    std::string refreshToken;
    // Short-term OAuth authorization code.
    std::string authorizationCode;
    // Unix timestamp of access token expiration.
    std::chrono::milliseconds expiresAt = std::chrono::milliseconds::zero();
    bool needValidateToken = false;

    bool empty() const
    {
        return credentials.authToken.empty()
            && refreshToken.empty()
            && authorizationCode.empty();
    }
};

struct CloudBindData
{
    /**%apidoc Globally unique id of System assigned by Cloud. */
    QString systemId;

    /**%apidoc Key, System uses to authenticate requests to any Cloud module. */
    QString authKey;

    /**%apidoc[opt] Cloud System owner email. Either `owner` or `organizationId` Must be filled. */
    QString owner;

    /**%apidoc[opt] Either `owner` or `organizationId` Must be filled. */
    QString organizationId;
};

struct CloudTokens
{
    QString accessToken;
    QString refreshToken;
};

/** Decode username from cloud bearer token value. Returns empty string in case of error. */
NX_VMS_CLIENT_CORE_API std::string usernameFromToken(std::string_view value);

/**
 * Whether the session was authenticated via SSO. Detected from the refresh token's access
 * scope (its "aud" claim): an SSO session carries an "ssoOrganizationId" attribute, while a plain
 * cloud session carries "cloudSystemId". Returns false if the token cannot be decoded.
 */
NX_VMS_CLIENT_CORE_API bool isSsoSession(std::string_view refreshToken);

/**
 * Decode the expiration time (its "exp" claim, UTC time since epoch) from cloud bearer token
 * value. Returns zero if the token cannot be decoded or has no "exp".
 */
NX_VMS_CLIENT_CORE_API std::chrono::seconds expirationTimeFromToken(std::string_view value);

NX_REFLECTION_ENUM_CLASS(OauthDataRequestError,
    alreadyOpenedDialog,
    /** User dismissed the OAuth dialog (Cancel, X, Esc). */
    dialogRejected,
    tokenValidationFailed,
    wrongThread,
    noParent,
    cloudLoginEmpty,
    unexpectedClientType,
    /**
     * Closed by code (`OauthClient::cancelled` or a fired `closeCondition`), not by the
     * user. A close on session end is reported as `dialogRejected` instead.
     */
    internalCancellation
);

using CloudAuthDataOrError = std::expected<CloudAuthData, OauthDataRequestError>;

/**
 * Request for the Cloud re-authorization. The handler must start it right away, and then finish
 * it either synchronously or asynchronously, when the user is done with the authorization.
 */
class NX_VMS_CLIENT_CORE_API CloudAuthRequest: public QObject
{
    Q_OBJECT

public:
    bool isStarted() const;
    bool isFinished() const;
    std::optional<OauthDataRequestError> error() const;

    void start();
    void finish(std::optional<OauthDataRequestError> error = {});

signals:
    void finished();

private:
    enum class State
    {
        none,
        started,
        finished,
    };

    State m_state = State::none;
    std::optional<OauthDataRequestError> m_error;
};

} // namespace nx::vms::client::core
