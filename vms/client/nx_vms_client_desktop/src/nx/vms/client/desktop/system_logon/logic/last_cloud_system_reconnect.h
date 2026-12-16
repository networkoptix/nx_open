// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <functional>

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QTimer>

namespace nx::vms::client::desktop {

/**
 * Reconnection to the cloud system after the cloud re-authorization. It is pending while the
 * user logs in to the cloud, and then while the system becomes accessible: the list of cloud
 * systems is requested only when the cloud status is already online.
 */
class LastCloudSystemReconnect
{
public:
    /** How long to wait for the system to become accessible after the cloud login. */
    static constexpr std::chrono::milliseconds kDefaultTimeout = std::chrono::seconds(30);

    explicit LastCloudSystemReconnect(std::chrono::milliseconds timeout = kDefaultTimeout)
    {
        m_timer.setSingleShot(true);
        m_timer.setInterval(timeout);
    }

    /**
     * The handler is called when the system does not become accessible in time. The reconnect is
     * not pending anymore at that moment.
     */
    void setTimeoutHandler(const QObject* context, std::function<void()> handler)
    {
        m_timer.callOnTimeout(context,
            [this, handler = std::move(handler)]()
            {
                m_stage = Stage::none;
                handler();
            });
    }

    bool isPending() const { return m_stage != Stage::none; }
    bool isWaitingForLogin() const { return m_stage == Stage::waitingForLogin; }
    bool isWaitingForSystem() const { return m_stage == Stage::waitingForSystem; }

    /**
     * The cloud system to reconnect to, as passed to the last startLogin() call. Empty if there is
     * nothing to reconnect to.
     */
    QString systemId() const { return m_systemId; }

    void startLogin(const QString& systemId)
    {
        m_timer.stop();
        m_stage = Stage::waitingForLogin;
        m_systemId = systemId;
    }

    void startWaitingForSystem()
    {
        m_stage = Stage::waitingForSystem;
        m_timer.start();
    }

    void finish()
    {
        m_timer.stop();
        m_stage = Stage::none;
    }

private:
    enum class Stage
    {
        none,
        waitingForLogin,
        waitingForSystem,
    };

    Stage m_stage = Stage::none;
    QString m_systemId;
    QTimer m_timer;
};

} // namespace nx::vms::client::desktop
