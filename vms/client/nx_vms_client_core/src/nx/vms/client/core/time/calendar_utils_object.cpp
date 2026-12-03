// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "calendar_utils_object.h"

#include <QtQml/QtQml>

#include "calendar_utils.h"

using namespace std::chrono;

namespace nx::vms::client::core {

CalendarUtilsObject::CalendarUtilsObject(QObject* parent): QObject(parent)
{
}

CalendarDate CalendarUtilsObject::dateFromTimestamp(
    qint64 timestampMs, const QTimeZone& timeZone) const
{
    return CalendarDate(calendar_utils::dateFromTimestamp(milliseconds(timestampMs), timeZone));
}

qint64 CalendarUtilsObject::addDays(qint64 timestampMs, int days, const QTimeZone& timeZone) const
{
    return calendar_utils::addDays(milliseconds(timestampMs), days, timeZone).count();
}

qint64 CalendarUtilsObject::addMonths(
    qint64 timestampMs, int months, const QTimeZone& timeZone) const
{
    return calendar_utils::addMonths(milliseconds(timestampMs), months, timeZone).count();
}

qint64 CalendarUtilsObject::startOfMonth(
    qint64 timestampMs, int months, const QTimeZone& timeZone) const
{
    return calendar_utils::startOfMonth(milliseconds(timestampMs), months, timeZone).count();
}

qint64 CalendarUtilsObject::timeOfDayMs(
    qint64 dayTimestampMs, int hour, int minute, const QTimeZone& timeZone) const
{
    return calendar_utils::timeOfDay(milliseconds(dayTimestampMs), hour, minute, timeZone).count();
}

void CalendarUtilsObject::registerQmlType()
{
    qmlRegisterSingletonType<CalendarUtilsObject>("nx.vms.client.core",
        1,
        0,
        "CalendarUtils",
        [](QQmlEngine*, QJSEngine*) { return new CalendarUtilsObject(); });
}

} // namespace nx::vms::client::core
