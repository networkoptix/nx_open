// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <memory>

#include <QtCore/QObject>
#include <QtCore/QString>

#include <nx/utils/impl_ptr.h>
#include <nx/utils/uuid.h>

namespace nx::vms::client::core {

class AbstractCloudStatusWatcher;
class EdgeDbConnection;
class EdgeDbDataLoader;
class EdgeDbDataProcessor;

} // namespace nx::vms::client::core

namespace nx::vms::client::mobile {

class OrganizationAccessWatcher;
class OrganizationStructureWatcher;

/**
 * A log in to an Organization, made by `OrganizationSessionManager`. Loads the Organization data,
 * which is a snapshot taken on the log in, creates the resources of its Sites from it, and
 * watches the structure of the Organization and the access to it.
 *
 * A failed loading is repeated and does not end the session: with a growing delay, or as soon as
 * the Cloud is online again.
 */
class OrganizationSession: public QObject
{
    Q_OBJECT

public:
    /** @param organizationName Name to show, the Organization data does not contain it. */
    OrganizationSession(
        nx::Uuid organizationId, const QString& organizationName, QObject* parent = nullptr);

    /** Removes at once the created resources which are not removed yet. */
    virtual ~OrganizationSession() override;

    nx::Uuid organizationId() const;
    QString organizationName() const;

    /** Starts the loading and the watching. */
    void start();

    /**
     * Stops the loading and the watching, and removes the created resources in portions: removing
     * thousands of them at once would block the UI. The known structure is kept.
     */
    void stop();

    /** Watcher of the Folders and Sites of the Organization. Null until the start. */
    OrganizationStructureWatcher* structureWatcher() const;

    /**
     * Whether the first loadings of the structure and of the data are finished, even with no
     * result, e.g. when the Cloud is offline: what to show is known or can't be known for now.
     */
    bool isLoaded() const;

signals:
    /** The User can't access the Organization anymore, see `OrganizationAccessWatcher`. */
    void accessLost();

    /** The session is loaded, see `isLoaded()`. */
    void loaded();

protected:
    // For the tests, which have no Cloud.

    OrganizationSession(nx::Uuid organizationId,
        const QString& organizationName,
        core::AbstractCloudStatusWatcher* cloudStatusWatcher,
        QObject* parent = nullptr);

    virtual std::unique_ptr<core::EdgeDbConnection> createConnection();

    virtual std::unique_ptr<core::EdgeDbDataProcessor> createDataProcessor(
        const core::EdgeDbDataLoader* loader);

    virtual std::unique_ptr<OrganizationAccessWatcher> createAccessWatcher();

    virtual std::unique_ptr<OrganizationStructureWatcher> createStructureWatcher();

    /** Delay of a loading retry: doubled after every failure, up to the maximum. */
    void setLoadRetryDelays(std::chrono::milliseconds first, std::chrono::milliseconds maximum);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
