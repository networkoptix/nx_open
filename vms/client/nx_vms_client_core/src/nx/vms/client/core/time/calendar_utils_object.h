// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QObject>
#include <QtCore/QTimeZone>

#include "calendar_date.h"

namespace nx::vms::client::core {

/** The calendar date and time math for QML, available there as the CalendarUtils singleton. */
class CalendarUtilsObject: public QObject
{
    Q_OBJECT

public:
    explicit CalendarUtilsObject(QObject* parent = nullptr);

    /** Calendar date of the timestamp in the time zone. */
    Q_INVOKABLE nx::vms::client::core::CalendarDate dateFromTimestamp(
        qint64 timestampMs, const QTimeZone& timeZone) const;

    /** See calendar_utils::addDays(). */
    Q_INVOKABLE qint64 addDays(qint64 timestampMs, int days, const QTimeZone& timeZone) const;

    /** See calendar_utils::addMonths(). */
    Q_INVOKABLE qint64 addMonths(qint64 timestampMs, int months, const QTimeZone& timeZone) const;

    /** See calendar_utils::startOfMonth(). */
    Q_INVOKABLE qint64 startOfMonth(
        qint64 timestampMs, int months, const QTimeZone& timeZone) const;

    /** See calendar_utils::timeOfDay(). */
    Q_INVOKABLE qint64 timeOfDayMs(
        qint64 dayTimestampMs, int hour, int minute, const QTimeZone& timeZone) const;

    static void registerQmlType();
};

} // namespace nx::vms::client::core
