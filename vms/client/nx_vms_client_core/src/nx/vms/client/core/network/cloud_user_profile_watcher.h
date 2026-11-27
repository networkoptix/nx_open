// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <memory>

#include <QtCore/QObject>
#include <QtCore/QPointer>

#include <nx/utils/coro/task.h>
#include <nx/utils/impl_ptr.h>
#include <nx/vms/client/core/network/cloud_api.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>

namespace nx::vms::client::core {

// Provides access to the current user profile data loaded from the cloud.
class NX_VMS_CLIENT_CORE_API CloudUserProfileWatcher: public QObject
{
    Q_OBJECT

    using base_type = QObject;

    Q_PROPERTY(CloudStatusWatcher* statusWatcher MEMBER m_statusWatcher NOTIFY statusWatcherChanged);

    Q_PROPERTY(QString fullName READ fullName NOTIFY fullNameChanged)
    /** "<FirstName> <LastNameInitial>.", or the name the user has when one of them is empty. */
    Q_PROPERTY(QString shortName READ shortName NOTIFY shortNameChanged)
    Q_PROPERTY(QUrl avatarUrl READ avatarUrl NOTIFY avatarUrlChanged)
    Q_PROPERTY(bool accountBelongsToOrganization
        READ accountBelongsToOrganization
        NOTIFY accountBelongsToOrganizationChanged)

public:
    CloudUserProfileWatcher(QObject* parent = nullptr);
    virtual ~CloudUserProfileWatcher() override;

    QString fullName() const;
    QString shortName() const;
    QUrl avatarUrl() const;

    bool accountBelongsToOrganization() const;

protected:
    coro::Task<> run();

private:
    void startPolling();
    coro::Task<> pollLoop();
    void resetProfile();

signals:
    void fullNameChanged();
    void shortNameChanged();
    void avatarUrlChanged();
    void accountBelongsToOrganizationChanged();

    void statusWatcherChanged();

private:
    QPointer<CloudStatusWatcher> m_statusWatcher;
    QString m_fullName;
    QString m_shortName;
    bool m_accountBelongsToOrganization = false;

    // Stops the polling coroutine on restart; the coroutine keeps it alive.
    std::shared_ptr<coro::StopSource> m_pollStopSource;

    // Last member: destroyed first, while the members the coroutines use are alive.
    coro::TaskScope m_taskScope;
};

} // namespace nx::vms::client::core
