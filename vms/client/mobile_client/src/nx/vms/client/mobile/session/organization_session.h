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

/**
 * A log in to an Organization, made by `OrganizationSessionManager`. Loads the Organization data,
 * which is a snapshot taken on the log in, creates the resources of its Sites from it, and
 * watches the access to the Organization.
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

    /** Starts the loading and the access watching. */
    void start();

    /**
     * Stops the loading and the access watching, and removes the created resources in portions:
     * removing thousands of them at once would block the UI.
     */
    void stop();

signals:
    /** The User can't access the Organization anymore, see `OrganizationAccessWatcher`. */
    void accessLost();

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

    /** Delay of a loading retry: doubled after every failure, up to the maximum. */
    void setLoadRetryDelays(std::chrono::milliseconds first, std::chrono::milliseconds maximum);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
