// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <functional>
#include <map>
#include <set>

#include <QtCore/QObject>
#include <QtCore/QString>

#include <nx/utils/uuid.h>

namespace nx::vms::client::core {

class SystemContext;
class EdgeDbDataLoader;

/**
 * Creates resources from the edgeDb Organization data in the contexts of the corresponding Sites.
 * The data is read from the loader, which owns it and must outlive the processor. The resources
 * are incomplete and marked with `Qn::fake`:
 * - Devices become temporary `CrossSystemCameraResource`s, which are filled with full data once
 *   the Site is connected. Devices of already connected Sites are not created, as such Sites
 *   load their Devices themselves;
 * - Layouts become `LayoutResource`s without items, which are to be loaded when a Layout is
 *   opened. Sites do not load their Layouts even when connected, so Layouts of connected Sites
 *   are created too.
 *
 * edgeDb returns only the Sites and records available to the current User, so no access checks
 * are done here. Resources are created again each time a Site context appears, so a Site without
 * a context or with a recreated one gets them too. Resources already present in the Site resource
 * pool are not changed, except the Devices without the Site data, e.g. the ones created for
 * cross-site Layouts: they are updated with the edgeDb data.
 *
 * The created resources stay in the Site resource pools when the processor is destroyed, call
 * `removeResources()` to remove them.
 */
class NX_VMS_CLIENT_CORE_API EdgeDbDataProcessor: public QObject
{
    Q_OBJECT

public:
    struct SiteContext
    {
        /** Null if there is no context for the Site. */
        SystemContext* systemContext = nullptr;

        /** Whether the Site context is connected and loads the Devices from the Site itself. */
        bool hasOwnDevices = false;
    };

    /**
     * Finds the context of the Site. Set from outside only by the tests, which have no Cloud and
     * so no cross-system contexts.
     */
    using ContextResolver = std::function<SiteContext(const QString& siteId)>;

    using UsedDevices = std::set<nx::Uuid>;

    /**
     * Returns ids of the Devices which are in use besides the Organization data and are not
     * removed with it. Set from outside only by the tests, which have no cross-site Layouts.
     */
    using UsedDevicesProvider = std::function<UsedDevices()>;

    /** Uses cross-system contexts of the Cloud Sites and the Devices of cross-site Layouts. */
    explicit EdgeDbDataProcessor(const EdgeDbDataLoader* loader, QObject* parent = nullptr);
    EdgeDbDataProcessor(const EdgeDbDataLoader* loader,
        ContextResolver contextResolver,
        UsedDevicesProvider usedDevicesProvider = {},
        QObject* parent = nullptr);

    /**
     * Creates the missing resources of a Site that has a new context. Does nothing until the
     * loader is ready. Connected to `CloudCrossSystemManager::systemFound()` by the first
     * constructor, public for the tests.
     */
    void onSiteContextAdded(const QString& siteId);

    /**
     * Removes the resources created by the processor from the Site resource pools. The ones in
     * use by now are kept: a Device or a Layout which has got its full data, and a Device placed
     * on a cross-site Layout. Thousands of resources block the thread for a noticeable time, use
     * `removeNextSiteResources()` to remove them in portions, and this method when the removal
     * can't be postponed, e.g. on destruction.
     */
    void removeResources();

    /** Does what `removeResources()` does, but for one Site only. */
    void removeNextSiteResources();

    /** Whether there are Sites with the created resources which are not removed yet. */
    bool hasResourcesToRemove() const;

private:
    /** Creates the resources of all Sites. Connected to `EdgeDbDataLoader::ready()`. */
    void onDataReady();

private:
    const EdgeDbDataLoader* const m_loader;
    ContextResolver m_contextResolver;
    UsedDevicesProvider m_usedDevicesProvider;

    /** Ids of the created resources by Site id. Some of them may not exist anymore. */
    std::map<QString, std::set<nx::Uuid>> m_createdResources;
};

} // namespace nx::vms::client::core
