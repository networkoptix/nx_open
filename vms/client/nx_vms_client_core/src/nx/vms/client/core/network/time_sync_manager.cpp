// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "time_sync_manager.h"

#include <utility>

#include <api/server_rest_connection.h>
#include <nx/utils/log/log.h>
#include <nx/utils/time.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/client/core/utils/application_wake_notifier.h>
#include <nx/vms/common/system_settings.h>

using namespace std::chrono;
using namespace nx::vms::common;

namespace nx::vms::client::core {

namespace {

milliseconds roundTrip(const SyncTimeReading& reading)
{
    return duration_cast<milliseconds>(reading.receivedAt - reading.sentAt);
}

milliseconds siteTimeAt(const SyncTimeReading& reading, steady_clock::time_point time)
{
    const auto stampedAt = reading.sentAt + (reading.receivedAt - reading.sentAt) / 2;
    return reading.siteTime + duration_cast<milliseconds>(time - stampedAt);
}

} // namespace

TimeSyncManager::TimeSyncManager(SystemContext* systemContext): SystemContextAware(systemContext)
{
    // Ticks often so that a failed request is retried soon; a successful one is not repeated
    // before syncTimeExchangePeriod has passed.
    connect(&m_timer, &QTimer::timeout, this, &TimeSyncManager::updateTime);

    connect(systemSettings(),
        &SystemSettings::timeSynchronizationSettingsChanged,
        this,
        &TimeSyncManager::resync);

    // The steady clock stops while the device sleeps, so the Site time lags after waking up.
    connect(appContext()->applicationWakeNotifier(),
        &ApplicationWakeNotifier::wokeUp,
        this,
        &TimeSyncManager::resync);
}

void TimeSyncManager::start()
{
    m_timer.start(systemSettings()->osTimeChangeCheckPeriod());
    resync();
}

void TimeSyncManager::stop()
{
    m_timer.stop();
    cancelRequest();
}

void TimeSyncManager::resync()
{
    cancelRequest(); //< A reading in flight may predate the change that asked for it.
    m_sinceLastSync.invalidate();
    updateTime();
}

void TimeSyncManager::updateTime()
{
    if (!m_timer.isActive() || m_request
        || !m_sinceLastSync.hasExpired(systemSettings()->syncTimeExchangePeriod()))
    {
        return;
    }

    requestTime();
}

void TimeSyncManager::requestTime()
{
    const auto api = connectedServerApi();
    if (!api)
        return;

    // A slower reply would be ignored anyway.
    const auto timeout = systemSettings()->maxDifferenceBetweenSynchronizedAndLocalTime();
    m_request = api->getSiteTime(
        timeout,
        [this](rest::Status success, rest::Handle requestId, SyncTimeReading reading)
        {
            if (requestId != m_request)
                return; //< Cancelled.

            m_request = 0;
            if (!success)
            {
                NX_DEBUG(this, "Can't read the Site time from the Server; will retry");
                m_firstReading.reset();
                return;
            }

            handleReading(reading);
        },
        this);
}

void TimeSyncManager::cancelRequest()
{
    m_firstReading.reset();
    if (const auto request = std::exchange(m_request, 0))
    {
        if (const auto api = connectedServerApi())
            api->cancelRequest(request);
    }
}

void TimeSyncManager::handleReading(const SyncTimeReading& reading)
{
    // As NTP does, keep the reading with the shortest round trip, since the error of halving it
    // grows with it. The first request may have to open a connection, so a second one follows.
    if (!m_firstReading)
    {
        m_firstReading = reading;
        requestTime();
        return;
    }

    const auto best = roundTrip(*m_firstReading) < roundTrip(reading) ? *m_firstReading : reading;
    m_firstReading.reset();

    if (roundTrip(best) > systemSettings()->maxDifferenceBetweenSynchronizedAndLocalTime())
    {
        NX_DEBUG(this, "Ignoring the Site time received after %1; will retry", roundTrip(best));
        return;
    }

    m_sinceLastSync.restart();
    setSyncTime(best);
}

void TimeSyncManager::setSyncTime(const SyncTimeReading& reading)
{
    const auto previousSiteTime = getSyncTime();
    const auto newSiteTime = siteTimeAt(reading, nx::utils::monotonicTime());

    // Each estimate is off by up to half its own round trip, so two of them may differ by about
    // a whole round trip.
    const bool isBeyondError = abs(newSiteTime - previousSiteTime)
        > roundTrip(reading) + systemSettings()->syncTimeEpsilon();
    if (!isBeyondError && m_reading.siteTime != milliseconds::zero())
        return; //< The first reading is kept anyway: until then the local clock stands in.

    {
        NX_MUTEX_LOCKER lock(&m_mutex);
        m_reading = reading;
    }

    NX_INFO(this,
        "Site time set to %1, %2 from the previous value, round trip %3",
        newSiteTime,
        newSiteTime - previousSiteTime,
        roundTrip(reading));
    if (isBeyondError)
        emit timeChanged(newSiteTime.count());
}

milliseconds TimeSyncManager::getSyncTime(bool* outIsTimeTakenFromInternet) const
{
    if (outIsTimeTakenFromInternet)
        *outIsTimeTakenFromInternet = false; //< Not read: nothing in the client shows it.

    NX_MUTEX_LOCKER lock(&m_mutex);
    if (m_reading.siteTime == milliseconds::zero())
        return nx::utils::millisSinceEpoch(); //< No reading yet: the local clock is all there is.

    return siteTimeAt(m_reading, nx::utils::monotonicTime());
}

} // namespace nx::vms::client::core
