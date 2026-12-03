// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "cloud_status_watcher.h"

#include <algorithm>

#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QUrl>

#include <network/cloud_system_data.h>
#include <network/system_helpers.h>
#include <nx/branding.h>
#include <nx/cloud/db/client/cdb_connection.h>
#include <nx/cloud/db/client/oauth_manager.h>
#include <nx/network/cloud/cloud_connect_controller.h>
#include <nx/network/socket_global.h>
#include <nx/reflect/json.h>
#include <nx/utils/async_handler_executor.h>
#include <nx/utils/deadline_timer.h>
#include <nx/utils/guarded_callback.h>
#include <nx/utils/log/log.h>
#include <nx/utils/math/fuzzy.h>
#include <nx/utils/scope_guard.h>
#include <nx/utils/std/algorithm.h>
#include <nx/utils/std_string_utils.h>
#include <nx/utils/string.h>
#include <nx/vms/api/data/cloud_system_data.h>
#include <nx/vms/api/data/peer_data.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/network/cloud_auth_data.h>
#include <nx/vms/client/core/network/cloud_connection_factory.h>
#include <nx/vms/client/core/network/cloud_token_remover.h>
#include <nx/vms/client/core/network/network_module.h>
#include <nx/vms/client/core/settings/client_core_settings.h>
#include <nx/vms/client/core/utils/application_wake_notifier.h>
#include <nx/vms/client/core/utils/cloud_session_token_updater.h>
#include <nx/vms/common/network/server_compatibility_validator.h>
#include <utils/common/id.h>
#include <utils/common/synctime.h>

#include "private/remote_connection_factory_cache.h"

using namespace nx::cloud::db::api;
using namespace std::chrono;

namespace nx::vms::client::core {

namespace {

static constexpr auto kSystemUpdateInterval = 100s;
static constexpr auto kReconnectInterval = 5s;
// A failing poll is repeated at kReconnectInterval up to five times, then at
// kSystemUpdateInterval until it succeeds again.
static constexpr int kUpdateSystemsTriesCount = 6;
static constexpr auto kUpdateSystemsRequestTimeout = 30s;

QnCloudSystemList getCloudSystemList(const SystemDataExList& systemsList)
{
    using namespace nx::vms::common;

    QnCloudSystemList result;

    for (const SystemDataEx& systemData: systemsList.systems)
    {
        const bool compatibleCustomization =
            ServerCompatibilityValidator::isCompatibleCustomization(
                QString::fromStdString(systemData.customization));

        if (!compatibleCustomization)
            continue;

        QnCloudSystem system;
        system.cloudId = QString::fromStdString(systemData.id);

        nx::vms::api::CloudSystemData data;
        system.localId = nx::reflect::json::deserialize(systemData.opaque, &data)
            ? data.localSystemId
            : guidFromArbitraryData(system.cloudId); //< Safety check, local id should be present.

        system.online = (systemData.stateOfHealth == SystemHealth::online);
        system.system2faEnabled = systemData.system2faEnabled;
        system.name = QString::fromStdString(systemData.name);
        system.ownerAccountEmail = QString::fromStdString(systemData.ownerAccountEmail());
        system.ownerFullName = QString::fromStdString(
            systemData.organizationName.empty()
                ? systemData.ownerFullName()
                : systemData.organizationName);
        system.authKey = {}; //< Intentionally skip saving.
        system.weight = systemData.usageFrequency;
        system.lastLoginTimeUtcMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            systemData.lastLoginTime.time_since_epoch())
                                        .count();
        system.version = QString::fromStdString(systemData.version);
        system.organizationId = QString::fromStdString(
            nx::cloud::db::api::getAttrValueOr(systemData.attributes, "organizationId", ""));
        system.isPending = helpers::isPendingCloudSystem(systemData.status);
        result.append(system);
    }

    return result;
}

} // namespace

struct CloudStatusWatcher::Private: public QObject
{
    CloudStatusWatcher* const q;
    std::shared_ptr<Connection> cloudConnection;
    std::unique_ptr<Connection> resendActivationConnection;

    QTimer* systemUpdateTimer = nullptr;
    nx::utils::DeadlineTimer updateSystemsRequestTimer;
    uint64_t updateSystemsRequestId = 0;
    int updateSystemsTriesLeft = kUpdateSystemsTriesCount;
    CloudStatusWatcher::Status status = CloudStatusWatcher::LoggedOut;
    CloudStatusWatcher::ErrorCode errorCode = CloudStatusWatcher::NoError;

    QnCloudSystemList cloudSystems;
    QnCloudSystemList recentCloudSystems;

    Private(CloudStatusWatcher* parent);

    void setCloudEnabled(bool enabled);
    bool cloudIsEnabled() const;
    bool is2FaEnabledForUser() const;

    using TimePoint = CloudStatusWatcher::TimePoint;
    /**
     * @brief Stops watcher from interacting with cloud from background
     * Background interaction with the cloud breaks user lockout feature in
     * ConnectToCloudDialog. Any request from the watcher is done with proper
     * user credentials, so it resets the counter for failed password attempts.
     * Mirrored from the parent class.
     * @param timeout: interaction will be automatically resumed after it expires.
     */
    void suppressCloudInteraction(CloudStatusWatcher::TimePoint::duration timeout);

    /**
     * @brief Resumes background interaction with the cloud.
     * Mirrored from the parent class.
     */
    void resumeCloudInteraction();

    bool checkSuppressed();

    const CloudAuthData& authData() const;
    bool setAuthData(CloudAuthData authData, AuthMode mode, bool removeExistingTokens = true);
    void removeCloudTokens(
        const CloudAuthData& authData, const std::shared_ptr<Connection>& connection);
    void logoutWithSsoSessionTermination();

    void saveCredentials() const;

    void updateSystems();

    void setCloudSystems(const QnCloudSystemList& newCloudSystems);
    void setRecentCloudSystems(const QnCloudSystemList& newRecentSystems);
    void updateCurrentCloudUserSecuritySettings();
    void updateStatusFromResultCode(ResultCode result);
    void setStatus(CloudStatusWatcher::Status newStatus, CloudStatusWatcher::ErrorCode error);

    void ensureCloudConnection();
    void resetCloudConnection();
    void updateConnection(AuthMode mode);
    void issueAccessToken();
    void onAccessTokenIssued(ResultCode result, IssueTokenResponse response,
        const GrantType& grantTupe = GrantType::password);
    void validateAccessToken();
    void scheduleConnectionRetryIfNeeded();
    void updateRefreshToken(const std::string& refreshToken);

private:
    enum class SuppressionMode
    {
        Resumed,
        Suppressed,
        SuppressedUntil,
    };

private:
    bool m_cloudIsEnabled = true;

    SuppressionMode m_suppression = SuppressionMode::Resumed;
    // Time limit for cloud suppression.
    TimePoint m_suppressUntil;

    CloudAuthData m_authData;
    AccountSecuritySettings m_accountSecuritySettings;
    std::unique_ptr<CloudSessionTokenUpdater> m_tokenUpdater;
    CloudTokenRemover m_tokenRemover;
};

CloudStatusWatcher::CloudStatusWatcher(QObject* parent): base_type(parent), d(new Private(this))
{
    const auto correctOfflineState = [this]()
    {
        switch (d->status)
        {
            case CloudStatusWatcher::Online:
                d->setRecentCloudSystems(cloudSystems());
                break;
            case CloudStatusWatcher::LoggedOut:
                d->setRecentCloudSystems(QnCloudSystemList());
                d->resetCloudConnection();
                break;
            default:
                break;
        }
    };

    connect(this, &CloudStatusWatcher::statusChanged, this, correctOfflineState);

    connect(this,
        &CloudStatusWatcher::cloudSystemsChanged,
        d.get(),
        &CloudStatusWatcher::Private::setRecentCloudSystems);
    connect(this,
        &CloudStatusWatcher::recentCloudSystemsChanged,
        this,
        [this]() { appContext()->coreSettings()->recentCloudSystems = recentCloudSystems(); });
}

CloudStatusWatcher::~CloudStatusWatcher()
{
}

nx::network::http::Credentials CloudStatusWatcher::credentials() const
{
    return d->authData().credentials;
}

nx::network::http::Credentials CloudStatusWatcher::remoteConnectionCredentials() const
{
    auto result = credentials();
    result.authToken = nx::network::http::BearerAuthToken(d->authData().refreshToken);
    return result;
}

QString CloudStatusWatcher::cloudLogin() const
{
    return QString::fromStdString(credentials().username);
}

bool CloudStatusWatcher::is2FaEnabledForUser() const
{
    return d->is2FaEnabledForUser();
}

void CloudStatusWatcher::logSession(const QString& cloudSystemId)
{
    if (!d->cloudConnection)
        return;

    d->cloudConnection->systemManager()->recordUserSessionStart(cloudSystemId.toStdString(),
        [this, cloudSystemId](ResultCode result)
        {
            if (result == ResultCode::ok)
                return;

            NX_INFO(this, "Error logging session %1: %2", cloudSystemId, result);
        });
}

void CloudStatusWatcher::resetAuthData()
{
    setAuthData(CloudAuthData(), AuthMode::login);
    appContext()->coreSettings()->setCloudAuthData(CloudAuthData());
}

void CloudStatusWatcher::logoutWithSsoSessionTermination()
{
    d->logoutWithSsoSessionTermination();
}

bool CloudStatusWatcher::isSsoLogoutComplete(const QUrl& navigatedUrl) const
{
    // The logout walks the browser through several URLs (the cloud "/sso" end-session, then possibly
    // an upstream IdP on another host) before returning to the cloud portal; that return - the cloud
    // host, off the "/sso" path - is what we treat as completion. Match the client's own cloud host
    // (it equals the post_logout_redirect_uri we sent) rather than a value parsed from the response,
    // so this still works if the response omits it.
    const auto cloudHost = QString::fromStdString(nx::network::SocketGlobals::cloud().cloudHost());
    const QString path = navigatedUrl.path();
    const bool isProviderPath = (path == "/sso" || path.startsWith("/sso/"));
    return !cloudHost.isEmpty() && navigatedUrl.host() == cloudHost && !isProviderPath;
}

int CloudStatusWatcher::ssoLogoutTimeoutMs() const
{
    return static_cast<int>(kSsoLogoutTimeout.count());
}

bool CloudStatusWatcher::setAuthData(const CloudAuthData& authData, AuthMode mode)
{
    RemoteConnectionFactoryCache::clearForUser(credentials().username);
    return d->setAuthData(authData, mode);
}

CloudStatusWatcher::ErrorCode CloudStatusWatcher::error() const
{
    return d->errorCode;
}

CloudStatusWatcher::Status CloudStatusWatcher::status() const
{
    return d->status;
}

bool CloudStatusWatcher::isCloudEnabled() const
{
    return d->cloudIsEnabled();
}

void CloudStatusWatcher::suppressCloudInteraction(TimePoint::duration timeout)
{
    d->suppressCloudInteraction(timeout);
}

void CloudStatusWatcher::resumeCloudInteraction()
{
    d->resumeCloudInteraction();
}

void CloudStatusWatcher::updateSystems()
{
    d->updateSystems();
}

void CloudStatusWatcher::resendActivationEmail(const QString& email)
{
    if (!d->resendActivationConnection)
    {
        d->resendActivationConnection =
            appContext()->networkModule()->cloudConnectionFactory()->createConnection();
    }

    const auto callback = [this](ResultCode result, AccountConfirmationCode /*code*/)
    {
        const bool success = result == ResultCode::ok || result == ResultCode::partialContent;

        emit activationEmailResent(success);
    };

    const AccountEmail account{email.toStdString()};
    const auto accountManager = d->resendActivationConnection->accountManager();
    accountManager->reactivateAccount(account, nx::utils::guarded(this, callback));
}

std::optional<QnCloudSystem> CloudStatusWatcher::cloudSystem(const QString& systemId) const
{
    for (const auto& cloudSystem: d->cloudSystems)
    {
        if (cloudSystem.cloudId == systemId)
            return cloudSystem;
    }

    return {};
}

QnCloudSystemList CloudStatusWatcher::cloudSystems() const
{
    return d->cloudSystems;
}

QnCloudSystemList CloudStatusWatcher::recentCloudSystems() const
{
    return d->recentCloudSystems;
}

void CloudStatusWatcher::updateRefreshToken(const std::string& refreshToken)
{
    d->updateRefreshToken(refreshToken);
}

void CloudStatusWatcher::saveUserSettings(const nx::vms::api::UserSettings& settings)
{
    AccountNotificationFilterSettings value{
        .eventFilter = settings.eventFilter,
        .messageFilter = settings.messageFilter};

    d->ensureCloudConnection();
    d->cloudConnection->accountManager()->updateAccountNotificationFilterSettings(
        std::move(value),
        [this](ResultCode errorCode)
        {
            if (errorCode != ResultCode::ok)
                NX_WARNING(this, "Error %1 while saving notification filter settings", errorCode);
        });
}

CloudStatusWatcher::Private::Private(CloudStatusWatcher* parent):
    QObject(parent),
    q(parent),
    recentCloudSystems(appContext()->coreSettings()->recentCloudSystems())
{
    updateSystemsRequestTimer.setRemainingTime(0ms);
    systemUpdateTimer = new QTimer(this);
    systemUpdateTimer->setSingleShot(true);
    systemUpdateTimer->callOnTimeout(
        [this]()
        {
            // Re-arm up front; the response shortens the interval if the request fails.
            systemUpdateTimer->start(kSystemUpdateInterval);
            updateSystems();
        });
    systemUpdateTimer->start(kSystemUpdateInterval);

    m_tokenUpdater = std::make_unique<CloudSessionTokenUpdater>(this);

    connect(m_tokenUpdater.get(), &CloudSessionTokenUpdater::sessionTokenExpiring, this,
        [this]()
        {
            if (q->status() != CloudStatusWatcher::Status::LoggedOut)
                issueAccessToken();
        });

    connect(appContext()->applicationWakeNotifier(), &ApplicationWakeNotifier::wokeUp, this,
        [this]()
        {
            // The pending poll may still be far away, and a request sent before the sleep is
            // answered late at best. Drop both and poll right now instead.
            ++updateSystemsRequestId;
            updateSystemsRequestTimer.forceExpire();
            updateSystemsTriesLeft = kUpdateSystemsTriesCount;
            systemUpdateTimer->start(0ms);
        });
}

bool CloudStatusWatcher::Private::cloudIsEnabled() const
{
    return m_cloudIsEnabled;
}

bool CloudStatusWatcher::Private::is2FaEnabledForUser() const
{
    // totpExistsForAccount field shows whether 2fa is enabled for cloud account.
    return m_accountSecuritySettings.totpExistsForAccount.value_or(false);
}

void CloudStatusWatcher::Private::setCloudEnabled(bool enabled)
{
    if (m_cloudIsEnabled == enabled)
        return;

    m_cloudIsEnabled = enabled;
    emit q->isCloudEnabledChanged();
}

void CloudStatusWatcher::Private::updateStatusFromResultCode(ResultCode result)
{
    setCloudEnabled(result != ResultCode::networkError && result != ResultCode::serviceUnavailable
        && result != ResultCode::accountBlocked);

    switch (result)
    {
        case ResultCode::ok:
            setStatus(CloudStatusWatcher::Online, CloudStatusWatcher::NoError);
            break;
        case ResultCode::badUsername:
            setStatus(CloudStatusWatcher::LoggedOut, CloudStatusWatcher::InvalidEmail);
            break;
        case ResultCode::notAuthorized:
        case ResultCode::forbidden:
            setStatus(CloudStatusWatcher::LoggedOut, CloudStatusWatcher::InvalidPassword);
            break;
        case ResultCode::accountNotActivated:
            setStatus(CloudStatusWatcher::LoggedOut, CloudStatusWatcher::AccountNotActivated);
            break;
        case ResultCode::accountBlocked:
            setStatus(CloudStatusWatcher::LoggedOut, CloudStatusWatcher::UserTemporaryLockedOut);
            ensureCloudConnection();
            issueAccessToken();
            break;
        default:
            setStatus(CloudStatusWatcher::Offline, CloudStatusWatcher::UnknownError);
            break;
    }
}

void CloudStatusWatcher::Private::updateSystems()
{
    if (!updateSystemsRequestTimer.hasExpired())
    {
        NX_DEBUG(this, "Systems list update is already in progress");
        return;
    }

    // Bump before anything can return early: from here on an answer to a previous request is
    // stale, whether or not this attempt sends one of its own.
    const auto requestId = ++updateSystemsRequestId;

    if (!cloudConnection || m_authData.credentials.authToken.empty()
        || status == CloudStatusWatcher::LoggedOut
        || !checkSuppressed())
    {
        NX_DEBUG(this, "Not updating systems list: connection %1, token %2, status %3",
            (bool) cloudConnection, !m_authData.credentials.authToken.empty(), status);
        return;
    }

    auto handler = nx::utils::AsyncHandlerExecutor(this).bind(
        [this, requestId](ResultCode result, const SystemDataExList& systemsList)
        {
            if (requestId != updateSystemsRequestId)
                return;

            updateSystemsRequestTimer.forceExpire();
            if (!cloudConnection || !checkSuppressed())
                return;

            const bool succeeded = (result == ResultCode::ok);

            if (succeeded)
                updateSystemsTriesLeft = kUpdateSystemsTriesCount;
            else if (updateSystemsTriesLeft > 0)
                --updateSystemsTriesLeft;

            const auto nextPoll = (!succeeded && updateSystemsTriesLeft > 0)
                ? kReconnectInterval
                : kSystemUpdateInterval;
            systemUpdateTimer->start(nextPoll);
            NX_DEBUG(this, "Systems list update result %1, next poll in %2", result, nextPoll);

            if (result == ResultCode::badUsername)
            {
                // Falling through would map this to LoggedOut and sign the user out; only a
                // rejected refresh grant may do that, see onAccessTokenIssued().
                m_tokenUpdater->updateTokenIfNeeded(/*force*/ true);
                return;
            }

            if (succeeded)
            {
                NX_DEBUG(this, "Successfully updated systems list");
                setCloudSystems(getCloudSystemList(systemsList));
                updateCurrentCloudUserSecuritySettings();
            }
            else
            {
                NX_ERROR(this, "Can't update systems list, error '%1'", result);
            }

            if (status == CloudStatusWatcher::UpdatingCredentials && !succeeded)
                return;

            updateStatusFromResultCode(result);
        });

    NX_DEBUG(this, "Updating systems list");
    Filter filter;
    filter.nameToValue[FilterField::systemStatus] = "deploymentReady|activated";
    updateSystemsRequestTimer.setRemainingTime(kUpdateSystemsRequestTimeout);
    cloudConnection->systemManager()->getSystemsFiltered(filter, std::move(handler));
}

void CloudStatusWatcher::Private::resetCloudConnection()
{
    cloudConnection.reset();
    updateSystemsRequestTimer.forceExpire();
    // Start the next connection with a clean slate, and ignore answers to the old one.
    ++updateSystemsRequestId;
    updateSystemsTriesLeft = kUpdateSystemsTriesCount;
}

void CloudStatusWatcher::Private::updateConnection(AuthMode mode)
{
    switch (mode)
    {
        case AuthMode::initial:
        case AuthMode::forced:
            setStatus(CloudStatusWatcher::Offline, CloudStatusWatcher::NoError);
            break;

        case AuthMode::login:
            setStatus(CloudStatusWatcher::LoggedOut, CloudStatusWatcher::NoError);
            break;

        case AuthMode::update:
            setStatus(CloudStatusWatcher::UpdatingCredentials, CloudStatusWatcher::NoError);
            break;
    }

    resetCloudConnection();

    const auto& credentials = m_authData.credentials;
    if (m_authData.empty())
    {
        const auto error = (mode == AuthMode::initial || credentials.username.empty())
            ? CloudStatusWatcher::NoError
            : CloudStatusWatcher::InvalidPassword;
        setStatus(CloudStatusWatcher::LoggedOut, error);
        setCloudSystems(QnCloudSystemList());
        return;
    }

    ensureCloudConnection();
    if (credentials.authToken.empty() || mode == AuthMode::forced || mode == AuthMode::update)
    {
        issueAccessToken();
    }
    else
    {
        cloudConnection->setCredentials(credentials);
        validateAccessToken();
    }
}

void CloudStatusWatcher::Private::onAccessTokenIssued(
    ResultCode result, IssueTokenResponse response, const GrantType& grantType)
{
    NX_DEBUG(
        this, "Issue token result: %1, error: %2", result, response.error.value_or(std::string()));

    if (!cloudConnection)
        return;

    if (result != ResultCode::ok)
    {
        if (grantType == GrantType::refresh_token
            && (result == ResultCode::notAuthorized || result == ResultCode::badUsername))
        {
            m_authData = {};
            setStatus(CloudStatusWatcher::LoggedOut, CloudStatusWatcher::InvalidPassword);
        }
        else
        {
            updateStatusFromResultCode(result);
            scheduleConnectionRetryIfNeeded();
        }
        return;
    }

    if (response.error)
    {
        if (*response.error == OauthManager::k2faRequiredError)
        {
            updateStatusFromResultCode(ResultCode::notAuthorized);
            return;
        }
        else
        {
            updateStatusFromResultCode(ResultCode::unknownError);
            return;
        }
    }

    m_authData.credentials.authToken = nx::network::http::BearerAuthToken(response.access_token);
    m_authData.refreshToken = response.refresh_token;
    m_authData.expiresAt = response.expires_at;
    m_authData.authorizationCode.clear();

    cloudConnection->setCredentials(m_authData.credentials);
    m_tokenUpdater->onTokenUpdated(m_authData.expiresAt);

    emit q->credentialsChanged();

    validateAccessToken();
};

void CloudStatusWatcher::Private::issueAccessToken()
{
    if (!NX_ASSERT(cloudConnection))
        return;

    IssueTokenRequest request;
    request.client_id = CloudConnectionFactory::clientId();
    if (!m_authData.refreshToken.empty())
    {
        request.grant_type = GrantType::refresh_token;
        request.refresh_token = m_authData.refreshToken;
    }
    else if (!m_authData.authorizationCode.empty())
    {
        request.grant_type = GrantType::authorization_code;
        request.code = m_authData.authorizationCode;
    }
    else
    {
        NX_ASSERT(false, "No authorization data.");
    }

    auto callback =
        [this, grant = request.grant_type](ResultCode result, IssueTokenResponse response)
        {
            onAccessTokenIssued(result, std::move(response), grant);
        };

    m_tokenUpdater->issueToken(request, std::move(callback), this);
}

void CloudStatusWatcher::Private::validateAccessToken()
{
    auto callback = nx::utils::AsyncHandlerExecutor(this).bind(
        [this](ResultCode result, TokenIntrospectionResponse response)
        {
            NX_DEBUG(this,
                "Introspect token result: %1, active: %2, error: %3",
                result,
                response.active,
                response.error);
            if (!cloudConnection)
                return;

            // Introspection reports an unknown, expired or revoked token as a successful request
            // with an inactive token.
            if (result == ResultCode::ok && !response.active)
                result = ResultCode::notAuthorized;

            if (result != ResultCode::ok)
            {
                updateStatusFromResultCode(result);
                // updateStatusFromResultCode() may have set status to Offline (e.g. on a
                // transient network error); schedule a retry of issueAccessToken() so the
                // connection recovers on its own instead of staying Offline until the next
                // unrelated trigger (e.g. a manual re-login).
                scheduleConnectionRetryIfNeeded();
                return;
            }

            const auto username = nx::utils::toLower(response.username);
            const bool loginChanged = (m_authData.credentials.username != username);
            m_authData.credentials.username = username;
            const auto isRefreshTokenChanged =
                appContext()->coreSettings()->cloudAuthData().refreshToken
                    != m_authData.refreshToken;

            NX_DEBUG(this, "Access token valid, username: %1", q->cloudLogin());

            updateStatusFromResultCode(result);
            saveCredentials();

            if (result == ResultCode::ok)
                q->updateSystems();
            if (loginChanged)
                emit q->cloudLoginChanged();
            if (isRefreshTokenChanged)
                emit q->refreshTokenChanged(m_authData.refreshToken);
        });

    cloudConnection->oauthManager()->introspectToken(
        {.token = m_authData.credentials.authToken.value}, std::move(callback));
}

void CloudStatusWatcher::Private::scheduleConnectionRetryIfNeeded()
{
    if (!cloudConnection || status != CloudStatusWatcher::Offline)
        return;

    QTimer::singleShot(kReconnectInterval,
        this,
        [this]()
        {
            if (!cloudConnection || status != CloudStatusWatcher::Offline)
                return;

            NX_DEBUG(this, "Retrying connection");
            issueAccessToken();
        });
}

void CloudStatusWatcher::Private::updateRefreshToken(const std::string& refreshToken)
{
    if (!cloudConnection || m_authData.refreshToken == refreshToken)
        return;

    NX_DEBUG(this, "Refresh token updated, length: %1", refreshToken.size());
    m_authData.refreshToken = refreshToken;
    issueAccessToken();
}

void CloudStatusWatcher::Private::ensureCloudConnection()
{
    if (cloudConnection)
        return;

    cloudConnection = appContext()->networkModule()->cloudConnectionFactory()->createConnection();
    NX_ASSERT(cloudConnection);
}

nx::cloud::db::client::Connection* CloudStatusWatcher::cloudConnection() const
{
    return dynamic_cast<nx::cloud::db::client::Connection*>(d->cloudConnection.get());
}

void CloudStatusWatcher::Private::setStatus(
    CloudStatusWatcher::Status newStatus, CloudStatusWatcher::ErrorCode newErrorCode)
{
    const bool isNewStatus = (status != newStatus);
    const bool isNewErrorCode = (errorCode != newErrorCode);
    const bool isJustLoggedOut = status == Online && newStatus == LoggedOut;

    if (!isNewStatus && !isNewErrorCode)
        return;

    // We have to update both values atomically
    status = newStatus;
    errorCode = newErrorCode;
    NX_DEBUG(this, "Updating cloud status: %1, error: %2", status, errorCode);

    // This should catch the case when user changes cloud password from browser.
    if (isNewStatus && status == CloudStatusWatcher::LoggedOut
        && (errorCode == CloudStatusWatcher::InvalidPassword
            || errorCode == CloudStatusWatcher::InvalidEmail))
    {
        NX_WARNING(this, "Forcing logout. Session expired or password was changed.");
        m_accountSecuritySettings = {};
        q->resetAuthData();
        emit q->forcedLogout();
    }

    if (isNewStatus)
    {
        if (status != Status::LoggedOut)
            updateCurrentCloudUserSecuritySettings(); //< Speedup security settings gathering.

        emit q->statusChanged(status);
    }

    if (isNewErrorCode)
        emit q->errorChanged(errorCode);

    if (isJustLoggedOut && errorCode != NoError && errorCode != UserTemporaryLockedOut)
        emit q->loggedOutWithError();
}

void CloudStatusWatcher::Private::setCloudSystems(const QnCloudSystemList& newCloudSystems)
{
    if (cloudSystems == newCloudSystems)
        return;

    cloudSystems = newCloudSystems;

    emit q->cloudSystemsChanged(cloudSystems);
}

void CloudStatusWatcher::Private::setRecentCloudSystems(
    const QnCloudSystemList& newRecentCloudSystems)
{
    if (recentCloudSystems == newRecentCloudSystems)
        return;

    recentCloudSystems = newRecentCloudSystems;

    emit q->recentCloudSystemsChanged();
}

void CloudStatusWatcher::Private::updateCurrentCloudUserSecuritySettings()
{
    if (!cloudConnection)
        return;

    auto callback = nx::utils::AsyncHandlerExecutor(this).bind(
        [this](ResultCode result, AccountSecuritySettings settings)
        {
            NX_VERBOSE(
                this, "Updated current security settings of the cloud user, status: %1.", result);

            bool has2FaChanged =
                m_accountSecuritySettings.totpExistsForAccount != settings.totpExistsForAccount;

            m_accountSecuritySettings = settings;

            if (has2FaChanged)
            {
                emit q->is2FaEnabledForUserChanged();
            }
        });

    cloudConnection->accountManager()->getSecuritySettings(std::move(callback));
}

void CloudStatusWatcher::Private::suppressCloudInteraction(TimePoint::duration timeout)
{
    if (timeout > std::chrono::milliseconds(0))
    {
        m_suppression = SuppressionMode::SuppressedUntil;
        // Updating suppression time only if it will be later than the current limit.
        TimePoint newTime = TimePoint::clock::now() + timeout;
        if (newTime > m_suppressUntil)
            m_suppressUntil = newTime;
    }
    else
    {
        m_suppression = SuppressionMode::Suppressed;
        m_suppressUntil = TimePoint::clock::now();
    }
}

void CloudStatusWatcher::Private::resumeCloudInteraction()
{
    m_suppression = SuppressionMode::Resumed;
}

bool CloudStatusWatcher::Private::checkSuppressed()
{
    if (m_suppression == SuppressionMode::Suppressed)
        return false;
    if (m_suppression == SuppressionMode::SuppressedUntil)
    {
        if (m_suppressUntil < TimePoint::clock::now())
        {
            m_suppression = SuppressionMode::Resumed;
            return true;
        }
        return false;
    }
    return true;
}

void CloudStatusWatcher::Private::removeCloudTokens(
    const CloudAuthData& authData, const std::shared_ptr<Connection>& connection)
{
    m_tokenRemover.removeToken(authData.refreshToken, connection);
    m_tokenRemover.removeToken(authData.credentials.authToken.value, connection);
}

bool CloudStatusWatcher::Private::setAuthData(
    CloudAuthData authData, AuthMode mode, bool removeExistingTokens)
{
    NX_ASSERT(!authData.credentials.authToken.isPassword());

    nx::utils::toLower(&authData.credentials.username);

    const bool userChanged = (m_authData.credentials.username != authData.credentials.username);
    const bool credentialsChanged = (m_authData.credentials != authData.credentials);

    // Removing current tokens from cloud. Skipped when the caller still needs the tokens valid for
    // an in-flight request (e.g. the SSO logout) and revokes them itself once it completes.
    if (removeExistingTokens)
        removeCloudTokens(m_authData, cloudConnection);

    m_authData = authData;
    m_tokenUpdater->onTokenUpdated(m_authData.expiresAt);

    updateConnection(mode);

    if (userChanged)
        emit q->cloudLoginChanged();
    if (credentialsChanged)
        emit q->credentialsChanged();

    return true;
}

void CloudStatusWatcher::Private::logoutWithSsoSessionTermination()
{
    const auto authData = m_authData;
    auto connection = cloudConnection; //< Keeps the connection alive across the async request.

    if (!connection || !authData.credentials.authToken.isBearerToken()
        || authData.credentials.authToken.value.empty()
        || !isSsoSession(authData.refreshToken))
    {
        q->resetAuthData();
        return;
    }

    const std::string redirectUri =
        "https://" + nx::network::SocketGlobals::cloud().cloudHost();
    const std::string customization = nx::branding::customization().toStdString();

    // The handler is delivered on the watcher's thread. The connection and auth data are captured
    // so the SSO request and the deferred token removal keep a live connection and valid tokens
    // even though the local auth data is cleared right away below.
    auto handler = nx::utils::AsyncHandlerExecutor(q).bind(
        [this, connection, authData](ResultCode result, SsoLogoutResponse response)
        {
            // Drive the browser through the IdP end-session URL only while still logged out: the
            // user may have started a new login before this (possibly slow) request returned, and
            // terminating the IdP session then would tear down the freshly established one.
            if (result == ResultCode::ok && !response.logout_url.empty()
                && status == CloudStatusWatcher::LoggedOut)
            {
                emit q->ssoLogoutUrlReady(QUrl(QString::fromStdString(response.logout_url)));
            }
            else if (result != ResultCode::ok)
            {
                NX_WARNING(q, "SSO logout request failed (%1); the provider session may persist",
                    result);
            }

            // Revoke the tokens captured at logout, by value via the captured connection - harmless
            // to any new session, so safe even if the user logged back in meanwhile.
            removeCloudTokens(authData, connection);
        });

    connection->oauthManager()->ssoLogout(redirectUri, customization, std::move(handler));

    // Switch to the logged-out state immediately so the welcome screen stops showing cloud systems.
    RemoteConnectionFactoryCache::clearForUser(authData.credentials.username);
    setAuthData(CloudAuthData(), AuthMode::login, /*removeExistingTokens*/ false);
    appContext()->coreSettings()->setCloudAuthData(CloudAuthData());
}

void CloudStatusWatcher::Private::saveCredentials() const
{
    if (status == CloudStatusWatcher::LoggedOut)
        return;

    appContext()->coreSettings()->setCloudAuthData(m_authData);
}

const CloudAuthData& CloudStatusWatcher::Private::authData() const
{
    return m_authData;
}

} // namespace nx::vms::client::core
