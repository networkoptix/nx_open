// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <optional>

#include <QtCore/QTimer>

#include <api/server_rest_connection_fwd.h>
#include <nx/utils/elapsed_timer.h>
#include <nx/utils/thread/mutex.h>
#include <nx/vms/client/core/system_context_aware.h>
#include <nx/vms/common/network/sync_time_reading.h>
#include <nx/vms/time/abstract_time_sync_manager.h>

namespace nx::vms::client::core {

/**
 * The time of the Site the client is connected to, read from the connected Server's runtimeInfo.
 *
 * Taking the request and the reply to travel equally long, the Server stamped its time halfway
 * between the moments the request was sent and the reply received. The Site time is that stamp
 * plus the local steady clock time since then, so changes of the local clock do not move it.
 *
 * getSyncTime() is thread-safe; the rest must be called from the thread that owns the object.
 */
class TimeSyncManager: public nx::vms::common::AbstractTimeSyncManager, public SystemContextAware
{
    Q_OBJECT

public:
    explicit TimeSyncManager(SystemContext* systemContext);

    virtual void start() override;
    virtual void stop() override;

    virtual std::chrono::milliseconds getSyncTime(
        bool* outIsTimeTakenFromInternet = nullptr) const override;

    virtual void resync() override;

private:
    void updateTime();
    void requestTime();
    void cancelRequest();
    void handleReading(const nx::vms::common::SyncTimeReading& reading);
    void setSyncTime(const nx::vms::common::SyncTimeReading& reading);

private:
    QTimer m_timer;

    /** Since the last reading that was kept; invalid until then. */
    nx::utils::ElapsedTimer m_sinceLastSync;

    /** The request in flight, or 0. */
    rest::Handle m_request = 0;

    /** The first reading of a pair, kept until the second one arrives. */
    std::optional<nx::vms::common::SyncTimeReading> m_firstReading;

    mutable nx::Mutex m_mutex;

    /** The reading the Site time is counted from; its siteTime is 0 until the first one. */
    nx::vms::common::SyncTimeReading m_reading;
};

} // namespace nx::vms::client::core
