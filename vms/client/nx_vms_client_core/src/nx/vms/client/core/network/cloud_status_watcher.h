// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <string>

#include <QtCore/QObject>
#include <QtCore/QUrl>

#include <network/cloud_system_data.h>
#include <nx/network/http/auth_tools.h>
#include <nx/utils/impl_ptr.h>

#include "abstract_cloud_status_watcher.h"

namespace nx::cloud::db::client { class Connection; }

namespace nx::vms::client::core {

struct CloudAuthData;

class NX_VMS_CLIENT_CORE_API CloudStatusWatcher: public AbstractCloudStatusWatcher
{
    using base_type = AbstractCloudStatusWatcher;

    Q_OBJECT
    Q_PROPERTY(ErrorCode error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString cloudLogin READ cloudLogin NOTIFY cloudLoginChanged)
    Q_PROPERTY(bool is2FaEnabledForUser READ is2FaEnabledForUser NOTIFY is2FaEnabledForUserChanged)

public:
    enum ErrorCode
    {
        NoError,
        InvalidEmail,
        InvalidPassword,
        UserTemporaryLockedOut,
        AccountNotActivated,
        UnknownError
    };
    Q_ENUM(ErrorCode)

    explicit CloudStatusWatcher(QObject* parent = nullptr);
    virtual ~CloudStatusWatcher() override;

    /** Username and access token without scope. */
    virtual nx::network::http::Credentials credentials() const override;
    /** Username and refresh token for issuing scoped tokens. */
    nx::network::http::Credentials remoteConnectionCredentials() const;

    /**
     * Cloud logout that also terminates the SSO identity provider session. For a non-SSO session it
     * simply calls resetAuthData(). For an SSO session it clears the local auth state immediately
     * (so the UI reflects the logout at once), then emits ssoLogoutUrlReady() with the provider's
     * logout URL for the UI to open in the in-app browser; the access token is kept valid for the
     * in-flight request and the cloud tokens are revoked only once it completes.
     */
    Q_INVOKABLE void logoutWithSsoSessionTermination();

    /**
     * Whether the SSO logout chain has finished, i.e. navigation returned to the cloud host off the
     * "/sso" IdP path.
     */
    Q_INVOKABLE bool isSsoLogoutComplete(const QUrl& navigatedUrl) const;

    // Timeout for the SSO logout browser navigation.
    static constexpr std::chrono::milliseconds kSsoLogoutTimeout = std::chrono::seconds(20);

    Q_INVOKABLE int ssoLogoutTimeoutMs() const;

    /** Options to update current credentials. */
    enum class AuthMode
    {
        /** Setup credentials on application start. Consider current state as logged out. */
        initial,

        /** Setup credentials on login to the cloud / bind system to the cloud. */
        login,

        /** Change credentials forcefully, logout from the current session. */
        forced,

        /** Change credentials, without logout from the current session. */
        update,
    };
    bool setAuthData(const CloudAuthData& authData, AuthMode mode);
    /** Logs out of the cloud. Does not end the SSO provider session. */
    void resetAuthData();

    QString cloudLogin() const;
    bool is2FaEnabledForUser() const;
    /** The expiration time of the refresh token, zero if logged out or not decoded. */
    std::chrono::seconds sessionExpirationTime() const;

    /** Stops updating the site list for good, dropping answers to requests already sent. */
    void stopUpdatingSystems();

    Status status() const override;
    ErrorCode error() const;

    void updateSystems();
    QnCloudSystemList cloudSystems() const override;

    void updateRefreshToken(const std::string& refreshToken);

    nx::cloud::db::client::Connection* cloudConnection() const;

signals:
    void forcedLogout();

    /** Emitted during logoutWithSsoSessionTermination() with the SSO provider's logout URL. */
    void ssoLogoutUrlReady(const QUrl& logoutUrl);
    void errorChanged(ErrorCode error);
    void is2FaEnabledForUserChanged();

    void refreshTokenChanged(const std::string& refreshToken);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::core

#define qnCloudStatusWatcher appContext()->cloudStatusWatcher()
