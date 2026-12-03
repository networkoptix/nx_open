// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <chrono>

#include <gtest/gtest.h>

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>

#include <nx/vms/client/core/time/calendar_utils.h>

using namespace std::chrono;

namespace nx::vms::client::core {
namespace test {
namespace {

// DST starts on 2026-03-29 at 02:00 (to 03:00) and ends on 2026-10-25 at 03:00 (to 02:00).
const QTimeZone kBerlin("Europe/Berlin");

// DST starts on 2026-10-04 at 02:00, the clock is moved forward by 30 minutes.
const QTimeZone kLordHowe("Australia/Lord_Howe");

const QTimeZone kLosAngeles("America/Los_Angeles");

milliseconds timestamp(const QDate& date, const QTime& time, const QTimeZone& timeZone)
{
    return milliseconds(QDateTime(date, time, timeZone).toMSecsSinceEpoch());
}

} // namespace

TEST(CalendarUtilsTest, dateFromTimestampDependsOnTimeZone)
{
    const auto utcTimestamp = timestamp(QDate(2026, 12, 1), QTime(3, 0), QTimeZone::utc());

    EXPECT_EQ(calendar_utils::dateFromTimestamp(utcTimestamp, kBerlin), QDate(2026, 12, 1));
    EXPECT_EQ(calendar_utils::dateFromTimestamp(utcTimestamp, kLosAngeles), QDate(2026, 11, 30));
}

TEST(CalendarUtilsTest, addDaysKeepsWallClockTimeOverDstStart)
{
    const auto from = timestamp(QDate(2026, 3, 30), QTime(10, 0), kBerlin);
    const auto result = calendar_utils::addDays(from, -7, kBerlin);

    EXPECT_EQ(result, timestamp(QDate(2026, 3, 23), QTime(10, 0), kBerlin));
    EXPECT_EQ(from - result, 7 * 24h - 1h);
}

TEST(CalendarUtilsTest, addDaysKeepsWallClockTimeOverDstEnd)
{
    const auto from = timestamp(QDate(2026, 10, 26), QTime(10, 0), kBerlin);
    const auto result = calendar_utils::addDays(from, -2, kBerlin);

    EXPECT_EQ(result, timestamp(QDate(2026, 10, 24), QTime(10, 0), kBerlin));
    EXPECT_EQ(from - result, 2 * 24h + 1h);
}

TEST(CalendarUtilsTest, addDaysKeepsWallClockTimeOverHalfHourDstShift)
{
    const auto from = timestamp(QDate(2026, 10, 5), QTime(10, 0), kLordHowe);
    const auto result = calendar_utils::addDays(from, -2, kLordHowe);

    EXPECT_EQ(result, timestamp(QDate(2026, 10, 3), QTime(10, 0), kLordHowe));
    EXPECT_EQ(from - result, 2 * 24h - 30min);
}

TEST(CalendarUtilsTest, addDaysMovesSkippedTimeAfterDstShift)
{
    const auto from = timestamp(QDate(2026, 3, 28), QTime(2, 30), kBerlin);

    EXPECT_EQ(calendar_utils::addDays(from, 1, kBerlin),
        timestamp(QDate(2026, 3, 29), QTime(3, 30), kBerlin));
}

TEST(CalendarUtilsTest, addMonthsLimitsDayByMonthLength)
{
    const auto from = timestamp(QDate(2026, 5, 31), QTime(10, 0), kBerlin);

    EXPECT_EQ(calendar_utils::addMonths(from, -3, kBerlin),
        timestamp(QDate(2026, 2, 28), QTime(10, 0), kBerlin));
    EXPECT_EQ(calendar_utils::addMonths(from, -12, kBerlin),
        timestamp(QDate(2025, 5, 31), QTime(10, 0), kBerlin));
}

TEST(CalendarUtilsTest, startOfMonthIsMidnightInTimeZone)
{
    const auto from = timestamp(QDate(2026, 4, 15), QTime(10, 0), kBerlin);

    // April starts in summer time, March in winter time.
    EXPECT_EQ(calendar_utils::startOfMonth(from, 0, kBerlin),
        timestamp(QDate(2026, 4, 1), QTime(0, 0), kBerlin));
    EXPECT_EQ(calendar_utils::startOfMonth(from, -1, kBerlin),
        timestamp(QDate(2026, 3, 1), QTime(0, 0), kBerlin));
}

TEST(CalendarUtilsTest, startOfMonthGoesToPreviousYear)
{
    const auto from = timestamp(QDate(2026, 1, 15), QTime(10, 0), kBerlin);

    EXPECT_EQ(calendar_utils::startOfMonth(from, -3, kBerlin),
        timestamp(QDate(2025, 10, 1), QTime(0, 0), kBerlin));
}

TEST(CalendarUtilsTest, timeOfDayIsWallClockTimeInTimeZone)
{
    const auto day = timestamp(QDate(2026, 12, 1), QTime(15, 0), kLosAngeles);

    EXPECT_EQ(calendar_utils::timeOfDay(day, 9, 45, kLosAngeles),
        timestamp(QDate(2026, 12, 1), QTime(9, 45), kLosAngeles));
}

TEST(CalendarUtilsTest, timeOfDayMovesSkippedTimeAfterDstShift)
{
    const auto day = timestamp(QDate(2026, 3, 29), QTime(0, 0), kBerlin);

    EXPECT_EQ(calendar_utils::timeOfDay(day, 2, 30, kBerlin),
        timestamp(QDate(2026, 3, 29), QTime(3, 30), kBerlin));
}

TEST(CalendarUtilsTest, timeOfDayTakesFirstOccurrenceOfRepeatedTime)
{
    const auto day = timestamp(QDate(2026, 10, 25), QTime(0, 0), kBerlin);

    // 02:30 in summer time.
    EXPECT_EQ(calendar_utils::timeOfDay(day, 2, 30, kBerlin),
        timestamp(QDate(2026, 10, 25), QTime(0, 30), QTimeZone::utc()));
}

TEST(CalendarUtilsTest, timeOfDayKeepsMinutesOverHalfHourDstShift)
{
    const auto day = timestamp(QDate(2026, 10, 4), QTime(0, 0), kLordHowe);
    const auto expected = timestamp(QDate(2026, 10, 4), QTime(2, 45), kLordHowe);

    EXPECT_EQ(calendar_utils::timeOfDay(day, 2, 45, kLordHowe), expected);
    // 02:15 is skipped, it is moved forward by the 30 minutes of the shift.
    EXPECT_EQ(calendar_utils::timeOfDay(day, 2, 15, kLordHowe), expected);
}

} // namespace test
} // namespace nx::vms::client::core
