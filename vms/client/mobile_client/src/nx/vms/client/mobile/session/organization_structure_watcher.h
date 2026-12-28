// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <map>
#include <optional>
#include <vector>

#include <QtCore/QObject>
#include <QtCore/QString>

#include <nx/utils/impl_ptr.h>
#include <nx/utils/uuid.h>

namespace nx::vms::client::core {

class AbstractCloudStatusWatcher;
struct GroupStructure;
struct SystemInOrganization;

} // namespace nx::vms::client::core

namespace nx::vms::client::mobile {

/**
 * Watches the Folders of an Organization and the Sites in them, the way the Welcome Screen shows
 * them, for an `OrganizationSession`. The structure is requested at once and then periodically;
 * a request with an unknown result, e.g. when the Cloud is offline, keeps the known structure and
 * is repeated as soon as the Cloud is online. The names of the Sites are not watched: the Cloud
 * provides them anyway.
 *
 * TODO: #esobolev MOBILE-3642: Split the structure, which the tree uses, from its polling, which
 * repeats the one of OrganizationAccessWatcher; OrganizationsModel loads the structure too.
 */
class OrganizationStructureWatcher: public QObject
{
    Q_OBJECT

public:
    struct Folder
    {
        QString name;

        bool operator==(const Folder& other) const = default;
    };

    /**
     * Ids of the Folders which contain a Site, from the top-level one to the one the Site is
     * placed in. Empty for a top-level Site and for a Site in an unknown Folder.
     */
    using FolderPath = std::vector<nx::Uuid>;

    struct Structure
    {
        std::map<nx::Uuid, Folder> folders;

        /** By Site id. */
        std::map<QString, FolderPath> siteFolderPaths;

        bool operator==(const Structure& other) const = default;
    };

    /** Watches the Cloud of the application. */
    explicit OrganizationStructureWatcher(nx::Uuid organizationId, QObject* parent = nullptr);

    virtual ~OrganizationStructureWatcher() override;

    static void registerQmlType();

    /** Makes the structure from the Cloud data. */
    static Structure makeStructure(const std::vector<core::GroupStructure>& groups,
        const std::vector<core::SystemInOrganization>& sites);

    nx::Uuid organizationId() const;

    /** Stops watching: the known structure is kept, but not requested and changed anymore. */
    void stop();

    /** Whether the first request is answered, even with an unknown result. */
    bool isLoaded() const;

    /**
     * Whether a structure is received. Until then it is empty, as if the Organization had no
     * Folders.
     */
    bool isKnown() const;

    const Structure& structure() const;

    /** Empty if there is no such Folder. */
    QString folderName(const nx::Uuid& folderId) const;

    /** Empty for a top-level Site and for an unknown one, see `FolderPath`. */
    const FolderPath& siteFolderPath(const QString& siteId) const;

signals:
    /** The first request is answered. */
    void loaded();

    /** The structure is changed. */
    void changed();

protected:
    // For the tests, which have no Cloud.

    OrganizationStructureWatcher(nx::Uuid organizationId,
        core::AbstractCloudStatusWatcher* cloudStatusWatcher,
        std::chrono::milliseconds updatePeriod,
        QObject* parent = nullptr);

    /**
     * Requests the structure. The result is passed to `handleStructure()`, at once or later, and
     * no new request is made until then.
     */
    virtual void requestStructure();

    /** Receives the structure, or nothing if it is not known. */
    void handleStructure(std::optional<Structure> structure);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
