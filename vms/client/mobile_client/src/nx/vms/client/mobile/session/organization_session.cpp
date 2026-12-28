// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organization_session.h"

#include <algorithm>
#include <chrono>

#include <QtCore/QPointer>
#include <QtCore/QTimer>

#include <nx/utils/log/log.h>
#include <nx/vms/client/core/cross_system/edge_db_data_loader.h>
#include <nx/vms/client/core/cross_system/edge_db_data_processor.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/core/network/edge_db_connection.h>
#include <nx/vms/client/mobile/application_context.h>

#include "organization_access_watcher.h"
#include "organization_structure_watcher.h"

namespace nx::vms::client::mobile {

namespace {

using namespace std::chrono;

using Status = core::AbstractCloudStatusWatcher::Status;

constexpr milliseconds kFirstLoadRetryDelay = 10s;
constexpr milliseconds kMaxLoadRetryDelay = 5min;

} // namespace

struct OrganizationSession::Private
{
    OrganizationSession* const q;
    const nx::Uuid organizationId;
    const QString organizationName;
    const QPointer<core::AbstractCloudStatusWatcher> cloudStatusWatcher;

    std::unique_ptr<core::EdgeDbConnection> connection;
    std::unique_ptr<core::EdgeDbDataLoader> loader;
    std::unique_ptr<core::EdgeDbDataProcessor> processor;
    std::unique_ptr<OrganizationAccessWatcher> accessWatcher;

    /** Kept until the destruction: the Resource Tree may use it after the stop. */
    std::unique_ptr<OrganizationStructureWatcher> structureWatcher;

    /** Between `start()` and `stop()`. */
    bool isRunning = false;

    /** The first loading of the data is finished, successfully or not. */
    bool isDataLoadingFinished = false;

    /** See isLoaded(): the first loadings of the data and the structure are finished. */
    bool isLoaded = false;

    // TODO: #esobolev Move the load retries to EdgeDbDataLoader, together with the retries of
    // the failed requests (MOBILE-3614).
    milliseconds firstLoadRetryDelay = kFirstLoadRetryDelay;
    milliseconds maxLoadRetryDelay = kMaxLoadRetryDelay;

    /** Delay of the next retry. */
    milliseconds loadRetryDelay = kFirstLoadRetryDelay;
    QTimer loadRetryTimer;

    /** A failed loading waits for the Cloud to be online. */
    bool isLoadingPostponed = false;

    /** Removes the created resources after the session is stopped. */
    QTimer cleanupTimer;

    Private(OrganizationSession* q,
        nx::Uuid organizationId,
        const QString& organizationName,
        core::AbstractCloudStatusWatcher* cloudStatusWatcher):
        q(q),
        organizationId(organizationId),
        organizationName(organizationName),
        cloudStatusWatcher(cloudStatusWatcher)
    {
        loadRetryTimer.setSingleShot(true);
        QObject::connect(&loadRetryTimer, &QTimer::timeout, q, [this]() { load(); });

        // A portion is removed in every iteration of the event loop.
        cleanupTimer.setInterval(0);
        QObject::connect(&cleanupTimer,
            &QTimer::timeout,
            q,
            [this]()
            {
                processor->removeNextSiteResources();
                if (!processor->hasResourcesToRemove())
                    finishCleanup();
            });

        QObject::connect(cloudStatusWatcher,
            &core::AbstractCloudStatusWatcher::statusChanged,
            q,
            [this](Status status)
            {
                if (status == Status::Online && isLoadingPostponed)
                    load();
            });
    }

    bool isCloudOnline() const
    {
        return cloudStatusWatcher && cloudStatusWatcher->status() == Status::Online;
    }

    void start()
    {
        connection = q->createConnection();
        loader = std::make_unique<core::EdgeDbDataLoader>(connection.get());
        processor = q->createDataProcessor(loader.get());

        // The processor is connected first, so the resources are created by the time the data
        // loading is reported as finished.
        QObject::connect(loader.get(),
            &core::EdgeDbDataLoader::ready,
            q,
            [this]()
            {
                loadRetryDelay = firstLoadRetryDelay;
                handleDataLoadingFinished();
            });
        QObject::connect(loader.get(),
            &core::EdgeDbDataLoader::failed,
            q,
            [this](const nx::network::rest::Result& error)
            {
                handleLoadingFailure(error);

                // The loading state ends anyway: the loading is retried in the background, and
                // the resources appear when it succeeds.
                handleDataLoadingFinished();
            });

        isRunning = true;
        load();

        accessWatcher = q->createAccessWatcher();
        QObject::connect(accessWatcher.get(),
            &OrganizationAccessWatcher::accessLost,
            q,
            [this]()
            {
                NX_INFO(q, "Access to the Organization %1 is lost", organizationId);
                emit q->accessLost();
            });

        structureWatcher = q->createStructureWatcher();
        QObject::connect(structureWatcher.get(),
            &OrganizationStructureWatcher::loaded,
            q,
            [this]() { updateLoaded(); });
    }

    void handleDataLoadingFinished()
    {
        if (isDataLoadingFinished)
            return;

        isDataLoadingFinished = true;
        updateLoaded();
    }

    void updateLoaded()
    {
        if (isLoaded || !isDataLoadingFinished || !structureWatcher
            || !structureWatcher->isLoaded())
        {
            return;
        }

        NX_DEBUG(q, "Organization %1 is loaded", organizationId);
        isLoaded = true;
        emit q->loaded();
    }

    void load()
    {
        loadRetryTimer.stop();
        isLoadingPostponed = false;

        if (isRunning)
            loader->start(organizationId);
    }

    void handleLoadingFailure(const nx::network::rest::Result& error)
    {
        // Requests are not sent when the Cloud is not online, so there is nothing to repeat
        // until it is back.
        if (!isCloudOnline())
        {
            NX_DEBUG(q,
                "Loading of the Organization %1 is postponed until the Cloud is online",
                organizationId);
            isLoadingPostponed = true;
            return;
        }

        NX_WARNING(q,
            "Loading of the Organization %1 failed: %2, to be repeated in %3",
            organizationId,
            error.errorString,
            loadRetryDelay);

        loadRetryTimer.start(loadRetryDelay);
        loadRetryDelay = std::min(loadRetryDelay * 2, maxLoadRetryDelay);
    }

    void stop()
    {
        isRunning = false;
        loadRetryTimer.stop();
        isLoadingPostponed = false;

        // Not destroyed: this may be called from a handler of its accessLost().
        if (accessWatcher)
            accessWatcher->stop();

        if (structureWatcher)
            structureWatcher->stop();

        if (loader)
            loader->stop();
    }

    /** Releases the parts, which are not needed when the created resources are removed. */
    void finishCleanup()
    {
        cleanupTimer.stop();
        accessWatcher.reset();
        processor.reset();
        loader.reset();
        connection.reset();
    }
};

OrganizationSession::OrganizationSession(
    nx::Uuid organizationId, const QString& organizationName, QObject* parent):
    OrganizationSession(
        organizationId, organizationName, appContext()->cloudStatusWatcher(), parent)
{
}

OrganizationSession::OrganizationSession(nx::Uuid organizationId,
    const QString& organizationName,
    core::AbstractCloudStatusWatcher* cloudStatusWatcher,
    QObject* parent):
    QObject(parent),
    d(new Private(this, organizationId, organizationName, cloudStatusWatcher))
{
}

OrganizationSession::~OrganizationSession()
{
    d->stop();

    if (d->processor)
        d->processor->removeResources();
}

nx::Uuid OrganizationSession::organizationId() const
{
    return d->organizationId;
}

QString OrganizationSession::organizationName() const
{
    return d->organizationName;
}

void OrganizationSession::start()
{
    d->start();
}

void OrganizationSession::stop()
{
    d->stop();

    if (d->processor)
        d->cleanupTimer.start();
}

OrganizationStructureWatcher* OrganizationSession::structureWatcher() const
{
    return d->structureWatcher.get();
}

bool OrganizationSession::isLoaded() const
{
    return d->isLoaded;
}

std::unique_ptr<core::EdgeDbConnection> OrganizationSession::createConnection()
{
    return std::make_unique<core::EdgeDbConnection>();
}

std::unique_ptr<core::EdgeDbDataProcessor> OrganizationSession::createDataProcessor(
    const core::EdgeDbDataLoader* loader)
{
    return std::make_unique<core::EdgeDbDataProcessor>(loader);
}

std::unique_ptr<OrganizationAccessWatcher> OrganizationSession::createAccessWatcher()
{
    return std::make_unique<OrganizationAccessWatcher>(d->organizationId);
}

std::unique_ptr<OrganizationStructureWatcher> OrganizationSession::createStructureWatcher()
{
    return std::make_unique<OrganizationStructureWatcher>(d->organizationId);
}

void OrganizationSession::setLoadRetryDelays(
    std::chrono::milliseconds first, std::chrono::milliseconds maximum)
{
    d->firstLoadRetryDelay = first;
    d->maxLoadRetryDelay = maximum;
    d->loadRetryDelay = first;
}

} // namespace nx::vms::client::mobile
