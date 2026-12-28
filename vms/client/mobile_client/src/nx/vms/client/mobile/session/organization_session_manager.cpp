// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organization_session_manager.h"

#include <memory>
#include <utility>

#include <QtCore/QPointer>
#include <QtQml/QtQml>

#include <nx/utils/log/log.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/mobile/application_context.h>

#include "organization_session.h"

namespace nx::vms::client::mobile {

struct OrganizationSessionManager::Private
{
    using Status = core::AbstractCloudStatusWatcher::Status;

    OrganizationSessionManager* const q;
    const QPointer<core::AbstractCloudStatusWatcher> cloudStatusWatcher;

    std::unique_ptr<OrganizationSession> session;

    /**
     * The ended session, which is removing its resources in portions. Destroyed when the next
     * session starts or the manager is destroyed; the rest is removed at once then.
     */
    std::unique_ptr<OrganizationSession> endedSession;

    Private(OrganizationSessionManager* q, core::AbstractCloudStatusWatcher* cloudStatusWatcher):
        q(q),
        cloudStatusWatcher(cloudStatusWatcher)
    {
        // Handled at once, not queued: a dialog explaining the Cloud log out is opened right
        // after and has to belong to the screen which is open by that time.
        QObject::connect(cloudStatusWatcher,
            &core::AbstractCloudStatusWatcher::statusChanged,
            q,
            [this](Status status) { handleCloudStatus(status); });
    }

    bool isCloudLoggedOut() const
    {
        return cloudStatusWatcher && cloudStatusWatcher->status() == Status::LoggedOut;
    }

    void handleCloudStatus(Status status)
    {
        if (status != Status::LoggedOut || !session)
            return;

        NX_INFO(q, "The User is logged out of the Cloud");
        finish(EndReason::CloudLoggedOut);
    }

    void start(nx::Uuid organizationId, const QString& organizationName)
    {
        NX_INFO(q, "Logging in to the Organization %1", organizationId);

        // The new session may be of the same Organization and create the same resources.
        endedSession.reset();

        session = q->createSession(organizationId, organizationName);
        QObject::connect(session.get(),
            &OrganizationSession::accessLost,
            q,
            [this]() { finish(EndReason::AccessLost); });
        QObject::connect(session.get(),
            &OrganizationSession::loaded,
            q,
            &OrganizationSessionManager::loadedChanged);
        session->start();
    }

    /** Ends the session, if any, and notifies about it. */
    void finish(EndReason reason)
    {
        if (!session)
            return;

        NX_INFO(q, "Logging out of the Organization %1", session->organizationId());

        const bool wasLoaded = session->isLoaded();

        // The resources are removed later, so the users of the session release them in time.
        session->stop();
        endedSession = std::move(session);

        emit q->organizationChanged();
        if (wasLoaded)
            emit q->loadedChanged();
        emit q->sessionEnded(reason);
    }
};

OrganizationSessionManager::OrganizationSessionManager(QObject* parent):
    OrganizationSessionManager(appContext()->cloudStatusWatcher(), parent)
{
}

OrganizationSessionManager::OrganizationSessionManager(
    core::AbstractCloudStatusWatcher* cloudStatusWatcher, QObject* parent):
    QObject(parent),
    d(new Private(this, cloudStatusWatcher))
{
}

OrganizationSessionManager::~OrganizationSessionManager()
{
}

void OrganizationSessionManager::registerQmlType()
{
    qmlRegisterUncreatableType<OrganizationSessionManager>("nx.vms.client.mobile",
        1,
        0,
        "OrganizationSessionManager",
        "Use windowContext.organizationSessionManager");
}

bool OrganizationSessionManager::isActive() const
{
    return !!d->session;
}

nx::Uuid OrganizationSessionManager::organizationId() const
{
    return d->session ? d->session->organizationId() : nx::Uuid();
}

QString OrganizationSessionManager::organizationName() const
{
    return d->session ? d->session->organizationName() : QString();
}

OrganizationStructureWatcher* OrganizationSessionManager::structureWatcher() const
{
    return d->session ? d->session->structureWatcher() : nullptr;
}

bool OrganizationSessionManager::isLoaded() const
{
    return d->session && d->session->isLoaded();
}

bool OrganizationSessionManager::logIn(nx::Uuid organizationId, const QString& organizationName)
{
    if (!NX_ASSERT(!organizationId.isNull()))
        return false;

    // E.g. an Organization tile is tapped before the Organizations are cleared on the log out.
    if (d->isCloudLoggedOut())
    {
        NX_DEBUG(this, "Not logged in to the Organization %1: no Cloud log in", organizationId);
        return false;
    }

    logOut();
    d->start(organizationId, organizationName);

    emit organizationChanged();
    return true;
}

void OrganizationSessionManager::logOut()
{
    d->finish(EndReason::LoggedOut);
}

std::unique_ptr<OrganizationSession> OrganizationSessionManager::createSession(
    nx::Uuid organizationId, const QString& organizationName)
{
    return std::make_unique<OrganizationSession>(organizationId, organizationName);
}

} // namespace nx::vms::client::mobile
