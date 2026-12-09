// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/cloud/db/api/oauth_data.h>
#include <nx/reflect/instrument.h>

namespace nx::cloud::oauth2::api {

struct GetSessionResponse
{
    /* True if the session exists and valid */
    bool active = false;

    /* True if the session was verified with a second factor */
    bool mfaVerified = false;

    /* For SSO sessions, IdP refresh token */
    std::optional<std::string> ssoRefreshToken;
};

NX_REFLECTION_INSTRUMENT(GetSessionResponse, (active)(mfaVerified)(ssoRefreshToken))

struct IssueServiceTokenResponse
{
    /**%apidoc The access token. This is an opaque string.*/
    std::string access_token;

    /**%apidoc Number of seconds the token will expire in.*/
    std::chrono::seconds expires_in;

    /**%apidoc Token expiration time. Milliseconds since the epoch, UTC.*/
    std::chrono::milliseconds expires_at;

    /**%apidoc Must be bearer.*/
    db::api::TokenType token_type;

    /**%apidoc Token access scope.*/
    std::string scope;

    /**%apidoc Error code.*/
    std::optional<std::string> error;
};

NX_REFLECTION_INSTRUMENT(IssueServiceTokenResponse, (access_token)(expires_in)(expires_at) \
    (token_type)(scope)(error))

class NX_OAUTH2_CLIENT_API ServiceTokenClaimSet: public nx::network::jwt::ClaimSet
{
public:
    // Oauth subject type. MUST be InternalService
    std::optional<std::string> subjectTyp() const;
    void setSubjectTyp(const std::string& val);
};

struct IssueServiceTokenRequest
{
    /**%apidoc The desired scope for a token. Only system scope is allowed */
    std::string scope;
};

NX_REFLECTION_INSTRUMENT(IssueServiceTokenRequest, (scope))

struct IssuePasswordResetCodeRequestV2
{
    /**%apidoc User account email.*/
    std::string accountEmail;

    /**%apidoc Account security sequence. The code is rejected once the account sequence
     * exceeds this value (e.g., after a password change).
     */
    int securitySequence = 0;

    /**%apidoc Number of seconds the code will expire in.*/
    std::optional<std::chrono::seconds> codeExpirationTimeout;
};

NX_REFLECTION_INSTRUMENT(IssuePasswordResetCodeRequestV2,
    (accountEmail)(securitySequence)(codeExpirationTimeout))

struct ServiceAccount
{
    std::string id;
    std::string name;
    std::string email;
    std::string scopes;
    std::chrono::seconds createdAt{0};
    std::string publicKey;
    bool disabled = false;
};

NX_REFLECTION_INSTRUMENT(ServiceAccount, (id)(name)(email)(scopes)(createdAt)(publicKey)(disabled))

struct CreateServiceAccountRequest
{
    std::string name;
    std::string scopes;
};

NX_REFLECTION_INSTRUMENT(CreateServiceAccountRequest, (name)(scopes))

// The privateKey field is returned only once.
struct CreateServiceAccountResponse
{
    ServiceAccount account;
    std::string privateKey;
};

NX_REFLECTION_INSTRUMENT(CreateServiceAccountResponse, (account)(privateKey))

// The privateKey field is returned only once, after key rotation.
struct UpdateServiceAccountKeyResponse
{
    std::string privateKey;
};

NX_REFLECTION_INSTRUMENT(UpdateServiceAccountKeyResponse, (privateKey))

// The only grant type supported by POST /oauth2/v1/serviceToken. Defined by RFC 7523.
static constexpr char kJwtBearerGrantType[] = "urn:ietf:params:oauth:grant-type:jwt-bearer";

struct IssueServiceAccountTokenRequest
{
    /**%apidoc Must be "urn:ietf:params:oauth:grant-type:jwt-bearer". */
    std::string grant_type;

    /**%apidoc A JWT signed with the service account private key. */
    std::string assertion;

    /**%apidoc[opt] Desired token access scope. Restricted by the service account scopes. */
    std::optional<std::string> scope;
};

NX_REFLECTION_INSTRUMENT(IssueServiceAccountTokenRequest, (grant_type)(assertion)(scope))

} // namespace nx::cloud::oauth2::api
