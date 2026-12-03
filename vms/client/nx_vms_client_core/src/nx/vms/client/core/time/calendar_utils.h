// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <functional>

#include <QtCore/QBitArray>
#include <QtCore/QDate>
#include <QtCore/QLocale>
#include <QtCore/QTimeZone>

#include <recording/time_period_list.h>

namespace nx::vms::client::core::calendar_utils {

constexpr int kMinYear = 1970;

constexpr int kMinMonth = 1;
constexpr int kMaxMonth = 12;

// As we directly manipulate with display offsets we have increased values and range despite the
// standard QTimeZone values.
const int kOffsetRange = std::abs(QTimeZone::MinUtcOffsetSecs)
    + QTimeZone::MaxUtcOffsetSecs;
const int kMaxDisplayOffset = std::chrono::milliseconds(
    std::chrono::seconds(kOffsetRange)).count();
const int kMinDisplayOffset = -kMaxDisplayOffset;

NX_VMS_CLIENT_CORE_API QDate firstWeekStartDate(const QLocale& locale, int year, int month);

NX_VMS_CLIENT_CORE_API QBitArray buildArchivePresence(
    const QnTimePeriodList& timePeriods,
    const std::chrono::milliseconds& startTimestamp,
    int count,
    const std::function<std::chrono::milliseconds(std::chrono::milliseconds)>& nextTimestamp);

/** Calendar date of the timestamp in the time zone. */
NX_VMS_CLIENT_CORE_API QDate dateFromTimestamp(
    std::chrono::milliseconds timestamp, const QTimeZone& timeZone);

/**
 * The same wall clock time the given number of calendar days later, or earlier for a negative
 * number. A time skipped by a DST shift is moved after the shift.
 */
NX_VMS_CLIENT_CORE_API std::chrono::milliseconds addDays(
    std::chrono::milliseconds timestamp, int days, const QTimeZone& timeZone);

/**
 * The same day and wall clock time the given number of months later, or earlier for a negative
 * number. The day is limited by the length of the resulting month.
 */
NX_VMS_CLIENT_CORE_API std::chrono::milliseconds addMonths(
    std::chrono::milliseconds timestamp, int months, const QTimeZone& timeZone);

/**
 * Start of the month which is the given number of months after the month of the timestamp, or
 * before it for a negative number.
 */
NX_VMS_CLIENT_CORE_API std::chrono::milliseconds startOfMonth(
    std::chrono::milliseconds timestamp, int months, const QTimeZone& timeZone);

/**
 * The given wall clock time in the day of the timestamp. A time skipped by a DST shift is moved
 * after the shift, a repeated time is taken in its first occurrence.
 */
NX_VMS_CLIENT_CORE_API std::chrono::milliseconds timeOfDay(
    std::chrono::milliseconds dayTimestamp, int hour, int minute, const QTimeZone& timeZone);

} // namespace nx::vms::client::core::calendar_utils
