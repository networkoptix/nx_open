// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "remote_session_timeout_watcher.h"

#include <QtCore/QTimer>

#include <core/resource/user_resource.h>
#include <nx/utils/log/log.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/client/core/watchers/user_watcher.h>
#include <nx/vms/common/system_settings.h>
#include <utils/common/synctime.h>

#include "cloud_status_watcher.h"
#include "private/remote_connection_factory_cache.h"
#include "remote_connection.h"
#include "remote_session.h"

using namespace std::chrono;
using namespace nx::vms::common;

namespace nx::vms::client::core {

namespace {

/** One minute precision is quite enough for session control. */
constexpr auto kTimerInterval = 1min;

/** First notification will be displayed a hour before session end. */
constexpr auto kFirstNotificationTime = 1h;

/** User will be forcefully disconnected when token estimated time is less than 3 seconds. */
constexpr auto kForceDisconnectTime = 3s;

/**
 * Second (and last) notification will be displayed 10 minutes before session end even if first one
 * was cancelled.
 */
constexpr auto kLastNotificationTime = 10min;

} // namespace

struct RemoteSessionTimeoutWatcher::Private
{
    QPointer<RemoteSession> session;
    std::optional<std::chrono::seconds> passwordSessionTimeoutLimit;
    std::optional<std::chrono::microseconds> passwordEnteredAt;

    std::optional<std::chrono::seconds> timeLeftWhenCancelled;
    bool notificationVisible = false;
    bool useSessionTimeoutLimitForCloud = false;
    bool cloudSessionExpirationEnabled = false;

    QTimer timer;

    std::optional<seconds> calculateTokenRemainingTime(RemoteConnectionPtr connection) const
    {
        if (const auto tokenExpirationTime = connection->sessionTokenExpirationTime())
            return duration_cast<seconds>(*tokenExpirationTime - qnSyncTime->currentTimePoint());

        return std::nullopt;
    }

    std::optional<seconds> temporaryTokenRemainingTime(const RemoteSession* session) const
    {
        const QnUserResourcePtr user = session->systemContext()->userWatcher()->user();
        return user ? user->temporarySessionExpiresIn() : std::nullopt;
    }

    std::optional<seconds> calculatePasswordRemainingTime() const
    {
        // Check if password is unlimited.
        if (!passwordSessionTimeoutLimit)
            return std::nullopt;

        if (!NX_ASSERT(passwordEnteredAt, "Workflow error, session is not established"))
            return std::nullopt;

        const auto timePassed = qnSyncTime->currentTimePoint() - *passwordEnteredAt;
        return duration_cast<seconds>(*passwordSessionTimeoutLimit - timePassed);
    }

    static bool isExpired(std::optional<seconds> remainingTime)
    {
        return remainingTime && remainingTime <= seconds::zero();
    }

    std::optional<seconds> calculateCloudSessionRemainingTime() const
    {
        if (!cloudSessionExpirationEnabled)
            return std::nullopt;

        const auto expirationTime = qnCloudStatusWatcher->sessionExpirationTime();
        if (expirationTime == seconds::zero())
            return std::nullopt;

        return duration_cast<seconds>(expirationTime - qnSyncTime->currentTimePoint());
    }

    std::optional<seconds> calculateSessionRemainingTime(RemoteConnectionPtr connection) const
    {
        if (connection->connectionInfo().isCloud())
        {
            auto remainingTime = calculateCloudSessionRemainingTime();

            if (useSessionTimeoutLimitForCloud && passwordSessionTimeoutLimit.has_value())
            {
                const auto siteRemainingTime =
                    duration_cast<seconds>(*passwordSessionTimeoutLimit - session->age());
                remainingTime = remainingTime
                    ? std::min(*remainingTime, siteRemainingTime)
                    : siteRemainingTime;
            }

            return remainingTime;
        }

        return connection->credentials().authToken.isBearerToken()
            ? calculateTokenRemainingTime(connection)
            : calculatePasswordRemainingTime();
    }

    bool sessionExpired(RemoteConnectionPtr connection) const
    {
        return isExpired(calculateSessionRemainingTime(connection));
    }

    SessionExpirationReason sessionExpirationReason(const RemoteSession* session)
    {
        if (session->connection()->connectionInfo().isCloud())
            return SessionExpirationReason::truncatedSessionToken;

        const auto temporaryTokenRemainingTime = this->temporaryTokenRemainingTime(session);

        // Time calculation error caused by duration cast from microseconds to seconds.
        const auto kTimeCalculationError = 5s;
        const auto reason = temporaryTokenRemainingTime
            && *temporaryTokenRemainingTime <= kForceDisconnectTime + kTimeCalculationError
                ? SessionExpirationReason::temporaryTokenExpired
                : SessionExpirationReason::sessionExpired;

        if (temporaryTokenRemainingTime)
            NX_VERBOSE(this, "Temporary token remaining time: %1", *temporaryTokenRemainingTime);

        return reason;
    }
};

//--------------------------------------------------------------------------------------------------

RemoteSessionTimeoutWatcher::RemoteSessionTimeoutWatcher(
    SystemSettings* settings,
    QObject* parent)
    :
    base_type(parent),
    d(new Private())
{
    d->passwordSessionTimeoutLimit = settings->sessionTimeoutLimit();
    d->useSessionTimeoutLimitForCloud = settings->useSessionTimeoutLimitForCloud();
    connect(settings, &SystemSettings::sessionTimeoutChanged, this,
        [this, settings]()
        {
            d->passwordSessionTimeoutLimit = settings->sessionTimeoutLimit();
            d->useSessionTimeoutLimitForCloud = settings->useSessionTimeoutLimitForCloud();
            tick();
        });

    d->timer.setInterval(kTimerInterval);
    connect(&d->timer, &QTimer::timeout, this, &RemoteSessionTimeoutWatcher::tick);
}

RemoteSessionTimeoutWatcher::~RemoteSessionTimeoutWatcher()
{
}

void RemoteSessionTimeoutWatcher::tick()
{
    auto connection = d->session->connection();
    if (!NX_ASSERT(connection))
        return;

    const std::optional<seconds> timeLeft = d->calculateSessionRemainingTime(connection);
    if (timeLeft)
        NX_VERBOSE(this, "Left %1", *timeLeft);

    if (d->sessionExpired(connection)
        || (timeLeft && *timeLeft <= kForceDisconnectTime))
    {
        NX_VERBOSE(this, "Session expired");
        if (d->notificationVisible)
        {
            d->timeLeftWhenCancelled.reset();
            d->notificationVisible = false;
            emit hideNotification();
        }

        emit sessionExpired(d->sessionExpirationReason(d->session));
        return;
    }

    NX_VERBOSE(this, "Session still active");

    // Try to disconnect user gracefully before session ends.
    if (timeLeft && (*timeLeft - kForceDisconnectTime < kTimerInterval))
        QTimer::singleShot(*timeLeft - kForceDisconnectTime, this, [this]() { tick(); });

    const bool isTimeToNotify = timeLeft && *timeLeft <= kFirstNotificationTime;
    const bool isTimeToLastNotify = timeLeft && *timeLeft <= kLastNotificationTime;
    const bool notificationWasCancelled = d->timeLeftWhenCancelled.has_value();
    bool notificationShouldBeVisible =
        ((isTimeToNotify && !notificationWasCancelled)
            || (isTimeToLastNotify && (*d->timeLeftWhenCancelled > kLastNotificationTime)));

    if (const auto temporaryTokenRemainingTime = d->temporaryTokenRemainingTime(d->session);
        temporaryTokenRemainingTime && timeLeft)
    {
        const auto deltaTime = *temporaryTokenRemainingTime - timeLeft.value();
        notificationShouldBeVisible &= deltaTime > kForceDisconnectTime;
    }

    if (notificationShouldBeVisible)
    {
        emit showNotification(duration_cast<minutes>(*timeLeft));
    }
    else if (d->notificationVisible)
    {
        emit hideNotification();
        d->timeLeftWhenCancelled.reset();
    }

    d->notificationVisible = notificationShouldBeVisible;

    // If user cancelled the first notification
    if (d->timeLeftWhenCancelled && (!isTimeToNotify || !timeLeft))
        d->timeLeftWhenCancelled.reset();
}

void RemoteSessionTimeoutWatcher::watchCloudSessionExpiration(bool value)
{
    d->cloudSessionExpirationEnabled = value;
}

void RemoteSessionTimeoutWatcher::sessionStarted(RemoteSession* session)
{
    NX_VERBOSE(this, "Session started");
    d->session = session;
    d->passwordEnteredAt = qnSyncTime->currentTimePoint();
    d->timer.start();

    // Update password expiration time if user enters password manually.
    if (NX_ASSERT(session))
    {
        connect(session,
            &RemoteSession::credentialsChanged,
            this,
            [this]()
            {
                d->passwordEnteredAt = qnSyncTime->currentTimePoint();
                tick();
            });

        connect(session,
            &RemoteSession::tokenExpirationTimeChanged,
            this,
            &RemoteSessionTimeoutWatcher::tick);

        tick();
    }
}

void RemoteSessionTimeoutWatcher::sessionStopped()
{
    NX_VERBOSE(this, "Session stopped");
    d->passwordEnteredAt.reset();
    d->timeLeftWhenCancelled.reset();
    d->timer.stop();
    d->session.clear();

    if (d->notificationVisible)
    {
        d->notificationVisible = false;
        emit hideNotification();
    }
}

void RemoteSessionTimeoutWatcher::notificationHiddenByUser()
{
    auto connection = d->session->connection();
    if (!NX_ASSERT(connection))
        return;

    d->timeLeftWhenCancelled = d->calculateSessionRemainingTime(connection);
    d->notificationVisible = false;
    emit hideNotification();
}

} // namespace nx::vms::client::core
