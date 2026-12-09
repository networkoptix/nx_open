// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <optional>

#include <QtCore/QObject>

#include <nx/utils/impl_ptr.h>
#include <nx/utils/uuid.h>

namespace nx::vms::client::mobile {

/**
 * Watches whether the User logged in to the Cloud can still log in to the Organization: it may be
 * removed, suspended or shut down, or the User permissions in it may be revoked. It is checked on
 * creation and then periodically, a check with an unknown result, e.g. when the Cloud is offline
 * or the User is logged out of it, is skipped.
 *
 * The signal is emitted only once, never from the constructor. The watcher must not be destroyed
 * by a handler of it, use `stop()` there.
 */
class OrganizationAccessWatcher: public QObject
{
    Q_OBJECT

public:
    /** Watches the Cloud of the application, with the access rule of the Welcome Screen. */
    explicit OrganizationAccessWatcher(nx::Uuid organizationId, QObject* parent = nullptr);

    virtual ~OrganizationAccessWatcher() override;

    /** Stops watching: the access is not checked anymore, and the signal is not emitted. */
    void stop();

signals:
    void accessLost();

protected:
    // For the tests, which have no Cloud.

    OrganizationAccessWatcher(
        nx::Uuid organizationId, std::chrono::milliseconds checkPeriod, QObject* parent = nullptr);

    /**
     * Requests whether the User can log in. The result is passed to `handleAccess()`, at once or
     * later, and no new request is made until then.
     */
    virtual void requestAccess();

    /** Receives whether the User can log in, or nothing if it is not known. */
    void handleAccess(std::optional<bool> canLogIn);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
