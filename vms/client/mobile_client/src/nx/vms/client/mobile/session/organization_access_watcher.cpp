// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organization_access_watcher.h"

#include <QtCore/QPointer>
#include <QtCore/QTimer>

#include <nx/utils/coro/task_utils.h>
#include <nx/utils/coro/when_all.h>
#include <nx/utils/log/log.h>
#include <nx/utils/url_query.h>
#include <nx/vms/client/core/access/organization_access.h>
#include <nx/vms/client/core/network/cloud_api.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/mobile/application_context.h>
#include <utils/common/delayed.h>

namespace nx::vms::client::mobile {

namespace {

using namespace std::chrono;

/** The Welcome Screen updates its Organizations with the same period. */
constexpr auto kCheckPeriod = 100s;

} // namespace

struct OrganizationAccessWatcher::Private
{
    OrganizationAccessWatcher* const q;
    const nx::Uuid organizationId;

    QTimer checkTimer;
    bool isChecking = false;

    /** The access is lost or the watching is stopped, the access is not checked anymore. */
    bool isStopped = false;

    Private(OrganizationAccessWatcher* q, nx::Uuid organizationId):
        q(q),
        organizationId(organizationId)
    {
    }

    void check()
    {
        if (isChecking || isStopped)
            return;

        isChecking = true;
        q->requestAccess();
    }

    void handleAccess(std::optional<bool> canLogIn)
    {
        isChecking = false;

        if (isStopped)
            return;

        if (!canLogIn)
        {
            NX_DEBUG(this, "Access to the Organization %1 is not known", organizationId);
            return;
        }

        if (*canLogIn)
        {
            NX_VERBOSE(this, "The User can log in to the Organization %1", organizationId);
            return;
        }

        NX_INFO(this, "The User can't log in to the Organization %1 anymore", organizationId);
        stop();
        emit q->accessLost();
    }

    void stop()
    {
        isStopped = true;
        checkTimer.stop();
    }

    /** Checks the access by the Channel Partners and the Organizations of the User. */
    nx::coro::FireAndForget requestCloudAccess(
        QPointer<core::CloudStatusWatcher> cloudStatusWatcher)
    {
        // The watcher may be destroyed before the result is received.
        co_await nx::coro::guard(q);
        co_await nx::coro::guard(cloudStatusWatcher.data());

        // The requests keep references to their parameters.
        nx::UrlQuery organizationsQuery;
        organizationsQuery.addQueryItem("includeChildOrgs", "true");

        auto [channelPartners, organizations] = co_await nx::coro::whenAll(
            core::cloudGet<core::ChannelPartnerList>(
                cloudStatusWatcher, core::kChannelPartnersPath),
            core::cloudGet<core::OrganizationList>(
                cloudStatusWatcher, core::kOrganizationsPath, organizationsQuery));

        // The lists are not received when the Cloud is not online or a request fails.
        if (!channelPartners || !organizations)
        {
            handleAccess(std::nullopt);
            co_return;
        }

        handleAccess(
            core::canLogInToOrganization(organizationId, *channelPartners, *organizations));
    }
};

OrganizationAccessWatcher::OrganizationAccessWatcher(nx::Uuid organizationId, QObject* parent):
    OrganizationAccessWatcher(organizationId, kCheckPeriod, parent)
{
}

OrganizationAccessWatcher::OrganizationAccessWatcher(
    nx::Uuid organizationId, std::chrono::milliseconds checkPeriod, QObject* parent):
    QObject(parent),
    d(new Private(this, organizationId))
{
    connect(&d->checkTimer, &QTimer::timeout, this, [this]() { d->check(); });
    d->checkTimer.start(checkPeriod);

    // The first check is posted: the signal can't be emitted before the watcher is connected to,
    // and `requestAccess()` of a derived class can't be called from the constructor.
    executeLater([this]() { d->check(); }, this);
}

OrganizationAccessWatcher::~OrganizationAccessWatcher()
{
}

void OrganizationAccessWatcher::stop()
{
    d->stop();
}

void OrganizationAccessWatcher::requestAccess()
{
    d->requestCloudAccess(appContext()->cloudStatusWatcher());
}

void OrganizationAccessWatcher::handleAccess(std::optional<bool> canLogIn)
{
    d->handleAccess(canLogIn);
}

} // namespace nx::vms::client::mobile
