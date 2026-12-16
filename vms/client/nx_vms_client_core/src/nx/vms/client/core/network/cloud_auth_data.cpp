// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "cloud_auth_data.h"

#include <optional>

#include <nx/cloud/db/client/data/access_scope.h>
#include <nx/network/jose/jwt.h>
#include <nx/utils/log/assert.h>
#include <nx/utils/std_string_utils.h>

namespace nx::vms::client::core {

static constexpr std::string_view kTokenPrefix = "nxcdb-";

namespace {

std::optional<nx::network::jwt::ClaimSet> decodeClaims(std::string_view token)
{
    if (token.starts_with(kTokenPrefix))
        token.remove_prefix(kTokenPrefix.size());

    if (auto result = nx::network::jws::decodeToken<nx::network::jwt::ClaimSet>(token))
        return result->payload;

    return std::nullopt;
}

} // namespace

std::string usernameFromToken(std::string_view value)
{
    if (const auto claims = decodeClaims(value))
        return nx::utils::toLower(claims->sub().value_or(""));

    return {};
}

bool isSsoSession(std::string_view refreshToken)
{
    const auto claims = decodeClaims(refreshToken);
    if (!claims)
        return false;

    const auto scope = nx::cloud::db::api::AccessScope::buildAccessScope(claims->aud().value_or(""));
    return scope
        && scope->attributes().count(nx::cloud::db::api::AccessScope::kSsoOrganizationId) > 0;
}

std::chrono::seconds expirationTimeFromToken(std::string_view value)
{
    if (const auto claims = decodeClaims(value))
        return claims->exp().value_or(std::chrono::seconds::zero());

    return std::chrono::seconds::zero();
}

//-------------------------------------------------------------------------------------------------

bool CloudAuthRequest::isStarted() const
{
    return m_state != State::none;
}

bool CloudAuthRequest::isFinished() const
{
    return m_state == State::finished;
}

std::optional<OauthDataRequestError> CloudAuthRequest::error() const
{
    return m_error;
}

void CloudAuthRequest::start()
{
    if (!NX_ASSERT(m_state == State::none))
        return;

    m_state = State::started;
}

void CloudAuthRequest::finish(std::optional<OauthDataRequestError> error)
{
    if (!NX_ASSERT(m_state != State::finished))
        return;

    m_error = error;
    m_state = State::finished;
    emit finished();
}

} // namespace nx::vms::client::core
