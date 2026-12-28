// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <memory>

#include <QtCore/QObject>
#include <QtCore/QString>

#include <nx/utils/impl_ptr.h>
#include <nx/utils/uuid.h>

Q_MOC_INCLUDE("nx/vms/client/mobile/session/organization_structure_watcher.h")

namespace nx::vms::client::core { class AbstractCloudStatusWatcher; }

namespace nx::vms::client::mobile {

class OrganizationSession;
class OrganizationStructureWatcher;

/**
 * Organization mode of the client: the User is logged in to an Organization and works with the
 * resources of all its Sites without connecting to each of them. It is a separate client state,
 * not a kind of a Site connection.
 *
 * Each log in is an `OrganizationSession`, there is at most one at a time. The resources of an
 * ended session are removed shortly after, but before the next session starts. The session is not
 * restored after the application restart.
 */
class OrganizationSessionManager: public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool active READ isActive NOTIFY organizationChanged)
    Q_PROPERTY(nx::Uuid organizationId READ organizationId NOTIFY organizationChanged)
    Q_PROPERTY(QString organizationName READ organizationName NOTIFY organizationChanged)
    Q_PROPERTY(nx::vms::client::mobile::OrganizationStructureWatcher* structureWatcher READ
            structureWatcher NOTIFY organizationChanged)
    Q_PROPERTY(bool loaded READ isLoaded NOTIFY loadedChanged)

public:
    /** Why the session has ended. */
    enum class EndReason
    {
        /** `logOut()` is called, e.g. by the User or by the start of a Site session. */
        LoggedOut,

        /**
         * The User is logged in to the Cloud, but can't log in to the Organization anymore, see
         * `OrganizationAccessWatcher`.
         */
        AccessLost,

        CloudLoggedOut,
    };
    Q_ENUM(EndReason)

    explicit OrganizationSessionManager(QObject* parent = nullptr);
    virtual ~OrganizationSessionManager() override;

    static void registerQmlType();

    /** Whether there is a session. */
    bool isActive() const;

    /** Null if there is no session. */
    nx::Uuid organizationId() const;

    QString organizationName() const;

    /**
     * Watcher of the Folders and Sites of the Organization of the session, null if there is no
     * session. Becomes null when the session ends, while the watcher lives on with the ended
     * session, until the next log in or the destruction of the manager.
     */
    OrganizationStructureWatcher* structureWatcher() const;

    /** Whether the session is loaded, see `OrganizationSession::isLoaded()`. */
    bool isLoaded() const;

    /**
     * Starts a session, which is active at once; the resources appear when the data is loaded.
     * The current session, if any, is ended first.
     * @param organizationName Name to show, the Organization data does not contain it.
     * @return Whether the session is started: it is not when the User is logged out of the Cloud.
     */
    Q_INVOKABLE bool logIn(nx::Uuid organizationId, const QString& organizationName);

    /** Ends the session. Does nothing if there is none. */
    Q_INVOKABLE void logOut();

signals:
    /** A session is started or ended. */
    void organizationChanged();

    /** The session is ended, emitted after `organizationChanged()`. */
    void sessionEnded(nx::vms::client::mobile::OrganizationSessionManager::EndReason reason);

    /** The session is loaded, or the loaded session is ended. */
    void loadedChanged();

protected:
    // For the tests, which have no Cloud.

    OrganizationSessionManager(
        core::AbstractCloudStatusWatcher* cloudStatusWatcher, QObject* parent = nullptr);

    virtual std::unique_ptr<OrganizationSession> createSession(
        nx::Uuid organizationId, const QString& organizationName);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::client::mobile
