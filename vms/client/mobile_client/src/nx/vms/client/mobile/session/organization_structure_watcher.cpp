// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organization_structure_watcher.h"

#include <utility>

#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtQml/QtQml>

#include <nx/utils/coro/task.h>
#include <nx/utils/log/log.h>
#include <nx/vms/client/core/network/cloud_api.h>
#include <nx/vms/client/core/network/cloud_requests/organization_structure.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/mobile/application_context.h>
#include <utils/common/delayed.h>

namespace nx::vms::client::mobile {

namespace {

using namespace std::chrono;

using Folder = OrganizationStructureWatcher::Folder;
using FolderPath = OrganizationStructureWatcher::FolderPath;
using Structure = OrganizationStructureWatcher::Structure;
using Status = core::AbstractCloudStatusWatcher::Status;

/** The Welcome Screen updates its Organizations with the same period. */
constexpr auto kUpdatePeriod = 100s;

/** @param paths Paths of the added Folders, each ends with the Folder itself. */
void addFolders(std::map<nx::Uuid, Folder>* folders,
    std::map<nx::Uuid, FolderPath>* paths,
    const std::vector<core::GroupStructure>& groups,
    const FolderPath& parentPath)
{
    for (const auto& group: groups)
    {
        if (group.id.isNull())
            continue;

        const auto [path, isAdded] = paths->try_emplace(group.id, parentPath);
        if (!isAdded) //< A Folder can't be placed in itself or in two places.
            continue;

        path->second.push_back(group.id);
        folders->emplace(group.id, Folder{.name = QString::fromStdString(group.name)});

        addFolders(folders, paths, group.children, path->second);
    }
}

} // namespace

struct OrganizationStructureWatcher::Private
{
    OrganizationStructureWatcher* const q;
    const nx::Uuid organizationId;
    const QPointer<core::AbstractCloudStatusWatcher> cloudStatusWatcher;

    /** Makes the next request after an answer. */
    QTimer updateTimer;

    bool isRequesting = false;

    /** The last answer is unknown and the Cloud was not online: requested once it is. */
    bool isWaitingForCloud = false;

    bool isStopped = false;
    bool isLoaded = false;
    bool isKnown = false;
    Structure structure;

    Private(OrganizationStructureWatcher* q,
        nx::Uuid organizationId,
        core::AbstractCloudStatusWatcher* cloudStatusWatcher):
        q(q),
        organizationId(organizationId),
        cloudStatusWatcher(cloudStatusWatcher)
    {
    }

    bool isCloudOnline() const
    {
        return cloudStatusWatcher && cloudStatusWatcher->status() == Status::Online;
    }

    void request()
    {
        if (isRequesting || isStopped)
            return;

        isRequesting = true;
        isWaitingForCloud = false;
        q->requestStructure();
    }

    void handleStructure(std::optional<Structure> value)
    {
        isRequesting = false;

        if (isStopped)
            return;

        // An unknown result while the Cloud is not online is retried when it is online, not by
        // the timer.
        if (!value && !isCloudOnline())
            isWaitingForCloud = true;
        else
            updateTimer.start();

        const bool isFirstAnswer = !isLoaded;
        isLoaded = true;

        if (value)
            isKnown = true;

        const bool isChanged = value && *value != structure;
        if (isChanged)
        {
            NX_VERBOSE(q,
                "Structure of the Organization %1 is changed: %2 Folders, %3 Sites",
                organizationId,
                value->folders.size(),
                value->siteFolderPaths.size());
            structure = std::move(*value);
        }
        else if (!value)
        {
            NX_DEBUG(q, "Structure of the Organization %1 is not known", organizationId);
        }

        if (isChanged)
            emit q->changed();

        if (isFirstAnswer)
            emit q->loaded();
    }

    void stop()
    {
        isStopped = true;
        isWaitingForCloud = false;
        updateTimer.stop();
    }

    void logRequestFailure(const char* data, nx::cloud::db::api::ResultCode error) const
    {
        NX_WARNING(q,
            "Failed to request the %1 of the Organization %2: %3",
            data,
            organizationId,
            nx::cloud::db::api::toString(error));
    }

    nx::coro::Task<> requestCloudStructure(QPointer<core::CloudStatusWatcher> cloudStatusWatcher)
    {
        const auto [groups, sites] =
            co_await core::cloudGetOrganizationStructure(cloudStatusWatcher, organizationId);

        // The data is not received when the Cloud is not online or a request fails.
        if (!groups || !sites)
        {
            if (!groups)
                logRequestFailure("Folders", groups.error());
            if (!sites)
                logRequestFailure("Sites", sites.error());

            handleStructure(std::nullopt);
            co_return;
        }

        handleStructure(makeStructure(*groups, sites->results));
    }

    // Destroyed first, with the watcher: stops the request before the members it uses go.
    nx::coro::TaskScope taskScope;
};

OrganizationStructureWatcher::OrganizationStructureWatcher(
    nx::Uuid organizationId, QObject* parent):
    OrganizationStructureWatcher(
        organizationId, appContext()->cloudStatusWatcher(), kUpdatePeriod, parent)
{
}

OrganizationStructureWatcher::OrganizationStructureWatcher(nx::Uuid organizationId,
    core::AbstractCloudStatusWatcher* cloudStatusWatcher,
    std::chrono::milliseconds updatePeriod,
    QObject* parent):
    QObject(parent),
    d(new Private(this, organizationId, cloudStatusWatcher))
{
    d->updateTimer.setSingleShot(true);
    d->updateTimer.setInterval(updatePeriod);
    connect(&d->updateTimer, &QTimer::timeout, this, [this]() { d->request(); });

    if (cloudStatusWatcher)
    {
        connect(cloudStatusWatcher,
            &core::AbstractCloudStatusWatcher::statusChanged,
            this,
            [this](Status status)
            {
                if (status == Status::Online && d->isWaitingForCloud)
                    d->request();
            });
    }

    // The first request is posted: the signals can't be emitted before the watcher is connected
    // to, and `requestStructure()` of a derived class can't be called from the constructor.
    executeLater([this]() { d->request(); }, this);
}

OrganizationStructureWatcher::~OrganizationStructureWatcher()
{
}

void OrganizationStructureWatcher::registerQmlType()
{
    qmlRegisterUncreatableType<OrganizationStructureWatcher>("nx.vms.client.mobile",
        1,
        0,
        "OrganizationStructureWatcher",
        "Use windowContext.organizationSessionManager.structureWatcher");
}

Structure OrganizationStructureWatcher::makeStructure(
    const std::vector<core::GroupStructure>& groups,
    const std::vector<core::SystemInOrganization>& sites)
{
    Structure result;
    std::map<nx::Uuid, FolderPath> folderPaths;
    addFolders(&result.folders, &folderPaths, groups, /*parentPath*/ {});

    for (const auto& site: sites)
    {
        const auto path = folderPaths.find(site.groupId);
        result.siteFolderPaths.emplace(site.systemId.toSimpleString(),
            path != folderPaths.end() ? path->second : FolderPath());
    }

    return result;
}

nx::Uuid OrganizationStructureWatcher::organizationId() const
{
    return d->organizationId;
}

void OrganizationStructureWatcher::stop()
{
    d->stop();
}

bool OrganizationStructureWatcher::isLoaded() const
{
    return d->isLoaded;
}

bool OrganizationStructureWatcher::isKnown() const
{
    return d->isKnown;
}

const Structure& OrganizationStructureWatcher::structure() const
{
    return d->structure;
}

QString OrganizationStructureWatcher::folderName(const nx::Uuid& folderId) const
{
    const auto folder = d->structure.folders.find(folderId);
    return folder != d->structure.folders.end() ? folder->second.name : QString();
}

const FolderPath& OrganizationStructureWatcher::siteFolderPath(const QString& siteId) const
{
    static const FolderPath kTopLevel;

    const auto path = d->structure.siteFolderPaths.find(siteId);
    return path != d->structure.siteFolderPaths.end() ? path->second : kTopLevel;
}

void OrganizationStructureWatcher::requestStructure()
{
    d->taskScope.spawn(d->requestCloudStructure(appContext()->cloudStatusWatcher()));
}

void OrganizationStructureWatcher::handleStructure(std::optional<Structure> structure)
{
    d->handleStructure(std::move(structure));
}

} // namespace nx::vms::client::mobile
