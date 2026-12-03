// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "calendar_utils.h"

#include <QtCore/QDateTime>

#include <nx/utils/log/assert.h>
#include <utils/common/synctime.h>

using namespace std::chrono;

namespace nx::vms::client::core::calendar_utils {

QDate firstWeekStartDate(const QLocale& locale, int year, int month)
{
    auto date = QDate(year, month, 1);
    const auto dayOfWeek = date.dayOfWeek();
    const auto firstDayOfWeek = locale.firstDayOfWeek();

    if (dayOfWeek == firstDayOfWeek)
        return date;

    int offset{};
    if (firstDayOfWeek < dayOfWeek)
        offset = firstDayOfWeek - dayOfWeek;
    else
        offset = firstDayOfWeek - dayOfWeek - 7;

    return date.addDays(offset);
}

NX_VMS_CLIENT_CORE_API QBitArray buildArchivePresence(
    const QnTimePeriodList& timePeriods,
    const milliseconds& startTimestamp,
    int count,
    const std::function<milliseconds(milliseconds)>& nextTimestamp)
{
    QBitArray result(count);

    milliseconds startTime = startTimestamp;

    for (int i = 0; i < count; /*no increment*/)
    {
        const auto it = timePeriods.findNearestPeriod(startTime.count(), true);
        if (it == timePeriods.cend())
            break;

        const auto chunkStartTime = it->startTimeMs;
        const auto chunkEndTime =
            it->isInfinite() ? qnSyncTime->currentMSecsSinceEpoch() : it->endTimeMs();

        milliseconds endTime = nextTimestamp(startTime);
        while (i < count && endTime.count() <= chunkStartTime)
        {
            ++i;
            startTime = endTime;
            endTime = nextTimestamp(startTime);
        }

        while (i < count && startTime.count() <= chunkEndTime)
        {
            result[i] = true;
            ++i;
            startTime = nextTimestamp(startTime);
        }

        if (it->isInfinite())
            break;
    }

    return result;
}

QDate dateFromTimestamp(milliseconds timestamp, const QTimeZone& timeZone)
{
    return QDateTime::fromMSecsSinceEpoch(timestamp.count(), timeZone).date();
}

milliseconds addDays(milliseconds timestamp, int days, const QTimeZone& timeZone)
{
    const auto dateTime = QDateTime::fromMSecsSinceEpoch(timestamp.count(), timeZone);
    return milliseconds(dateTime.addDays(days).toMSecsSinceEpoch());
}

milliseconds addMonths(milliseconds timestamp, int months, const QTimeZone& timeZone)
{
    const auto dateTime = QDateTime::fromMSecsSinceEpoch(timestamp.count(), timeZone);
    return milliseconds(dateTime.addMonths(months).toMSecsSinceEpoch());
}

milliseconds startOfMonth(milliseconds timestamp, int months, const QTimeZone& timeZone)
{
    const QDate date = dateFromTimestamp(timestamp, timeZone);
    const QDate monthStart = QDate(date.year(), date.month(), 1).addMonths(months);
    return milliseconds(monthStart.startOfDay(timeZone).toMSecsSinceEpoch());
}

milliseconds timeOfDay(milliseconds dayTimestamp, int hour, int minute, const QTimeZone& timeZone)
{
    const QTime time(hour, minute);
    if (!NX_ASSERT(time.isValid(), "Invalid time %1:%2", hour, minute))
        return dayTimestamp;

    // The offset before a DST shift is used for the shifted time: a skipped time lands after the
    // shift, a repeated time is the first one.
    constexpr auto kResolution = QDateTime::TransitionResolution::RelativeToBefore;
    const QDate date = dateFromTimestamp(dayTimestamp, timeZone);
    return milliseconds(QDateTime(date, time, timeZone, kResolution).toMSecsSinceEpoch());
}

} // namespace nx::vms::client::core::calendar_utils
