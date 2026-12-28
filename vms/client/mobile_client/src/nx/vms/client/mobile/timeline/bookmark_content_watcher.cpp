// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "bookmark_content_watcher.h"

#include <memory>

#include <QtCore/QTimer>

#include <camera/camera_bookmarks_manager.h>
#include <core/resource/resource.h>
#include <nx/utils/scoped_connections.h>
#include <nx/vms/client/core/event_search/utils/bookmark_search_utils.h>
#include <nx/vms/client/core/media/chunk_provider.h>
#include <nx/vms/client/core/system_context.h>

namespace nx::vms::client::mobile {
namespace timeline {

struct BookmarkContentWatcher::Private
{
    BookmarkContentWatcher* const q;
    const QPointer<core::ChunkProvider> resourceHolder;
    const QString textFilter;
    const std::unique_ptr<QTimer> updateTimer{new QTimer{}};
    rest::Handle requestHandle{};
    nx::utils::ScopedConnection remoteIdChangedConnection;

    void updateState()
    {
        q->setHasContent(std::nullopt);
        updateTimer->stop();
        requestHandle = {};
        remoteIdChangedConnection.reset();

        if (!NX_ASSERT(resourceHolder) || !resourceHolder->resource())
            return;

        if (const auto systemContext =
                core::SystemContext::fromResource(resourceHolder->resource()))
        {
            remoteIdChangedConnection.reset(QObject::connect(systemContext,
                &core::SystemContext::remoteIdChanged,
                q,
                [this](const nx::Uuid& id)
                {
                    if (!id.isNull()) //< The Site is connected.
                        requestUpdate();
                }));
        }

        requestUpdate();
        updateTimer->start();
    }

    void requestUpdate()
    {
        if (!NX_ASSERT(resourceHolder) || !resourceHolder->resource() || q->isForced())
            return;

        const auto systemContext = core::SystemContext::fromResource(resourceHolder->resource());
        if (!systemContext || !systemContext->connection()) //< Requested once it is connected.
            return;

        QnCameraBookmarkSearchFilter filter;
        filter.cameras.insert(resourceHolder->resource()->getId());
        filter.text = core::formatFilterText(textFilter, systemContext);
        filter.limit = 1;

        requestHandle = systemContext->cameraBookmarksManager()->getBookmarksAsync(filter,
            [this](bool success, rest::Handle handle, QnCameraBookmarkList result)
            {
                if (handle == requestHandle && success)
                    q->setHasContent(!result.empty());
            },
            q);
    }
};

BookmarkContentWatcher::BookmarkContentWatcher(core::ChunkProvider* resourceHolder,
    const QString& textFilter,
    std::chrono::seconds updateInterval):
    d(new Private{.q = this, .resourceHolder = resourceHolder, .textFilter = textFilter.trimmed()})
{
    if (!NX_ASSERT(d->resourceHolder))
        return;

    d->updateTimer->callOnTimeout([this]() { d->requestUpdate(); });
    d->updateTimer->setInterval(updateInterval);

    connect(d->resourceHolder, &core::ChunkProvider::resourceChanged, this,
        [this]() { d->updateState(); });

    d->updateState();
}

BookmarkContentWatcher::~BookmarkContentWatcher()
{
    // Required here for forward-declared scoped pointer destruction.
}

} // namespace timeline
} // namespace nx::vms::client::mobile
