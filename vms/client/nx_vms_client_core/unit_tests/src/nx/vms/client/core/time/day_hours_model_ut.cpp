// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <chrono>
#include <optional>

#include <gtest/gtest.h>

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>

#include <nx/vms/client/core/time/day_hours_model.h>
#include <recording/time_period.h>

using namespace std::chrono;

namespace nx::vms::client::core {
namespace test {
namespace {

// DST starts on 2026-03-29 at 02:00 (to 03:00) and ends on 2026-10-25 at 03:00 (to 02:00).
const QTimeZone kBerlin("Europe/Berlin");

// DST starts on 2026-09-06 at 00:00 (to 01:00), so this day has no midnight.
const QTimeZone kSantiago("America/Santiago");

// DST starts on 2026-10-04 at 02:00, the clock is moved forward by 30 minutes.
const QTimeZone kLordHowe("Australia/Lord_Howe");

constexpr int kHoursPerDay = 24;

qint64 timestampMs(const QDate& date, const QTime& time, const QTimeZone& timeZone)
{
    return QDateTime(date, time, timeZone).toMSecsSinceEpoch();
}

int offsetFromUtcS(qint64 timestampMs, const QTimeZone& timeZone)
{
    return QDateTime::fromMSecsSinceEpoch(timestampMs, timeZone).offsetFromUtc();
}

} // namespace

struct DayHoursModelTest: testing::Test
{
    DayHoursModel model;

    void setDay(const QDate& date, const QTimeZone& timeZone)
    {
        model.setTimeZone(timeZone);
        model.setDate(date);
    }

    bool isHourValid(int hour) const
    {
        return model.index(hour).data(DayHoursModel::IsHourValidRole).toBool();
    }

    std::optional<QnTimePeriod> hourRange(int hour) const
    {
        const auto value = model.index(hour).data(DayHoursModel::TimeRangeRole);
        if (!value.isValid())
            return std::nullopt;

        return value.value<QnTimePeriod>();
    }

    // The ranges of the valid hours follow each other and cover the whole day.
    void expectHoursCoverDay() const
    {
        const QnTimePeriod dayRange = model.dayRange();
        qint64 expectedStartMs = dayRange.startTimeMs;

        for (int hour = 0; hour < kHoursPerDay; ++hour)
        {
            const auto range = hourRange(hour);
            EXPECT_EQ(range.has_value(), isHourValid(hour)) << "Hour " << hour;
            if (!range)
                continue;

            EXPECT_EQ(range->startTimeMs, expectedStartMs) << "Hour " << hour;
            EXPECT_GT(range->durationMs, 0) << "Hour " << hour;
            expectedStartMs = range->endTimeMs();
        }

        EXPECT_EQ(expectedStartMs, dayRange.endTimeMs());
    }
};

TEST_F(DayHoursModelTest, regularDay)
{
    const QDate date(2026, 6, 10);
    setDay(date, kBerlin);

    for (int hour = 0; hour < kHoursPerDay; ++hour)
    {
        ASSERT_TRUE(isHourValid(hour)) << "Hour " << hour;
        EXPECT_EQ(hourRange(hour)->startTimeMs, timestampMs(date, QTime(hour, 0), kBerlin));
        EXPECT_EQ(milliseconds(hourRange(hour)->durationMs), 1h) << "Hour " << hour;
    }

    EXPECT_EQ(model.dayRange().startTimeMs, date.startOfDay(kBerlin).toMSecsSinceEpoch());
    EXPECT_EQ(milliseconds(model.dayRange().durationMs), 24h);
    expectHoursCoverDay();
}

TEST_F(DayHoursModelTest, hourSkippedByDstStartIsInvalid)
{
    const QDate date(2026, 3, 29);
    setDay(date, kBerlin);

    EXPECT_FALSE(isHourValid(2));
    EXPECT_FALSE(hourRange(2).has_value());

    // The hour before the shift lasts one hour and ends at 03:00 of the summer time.
    ASSERT_TRUE(isHourValid(1));
    EXPECT_EQ(hourRange(1)->startTimeMs, timestampMs(date, QTime(1, 0), kBerlin));
    EXPECT_EQ(hourRange(1)->endTimeMs(), timestampMs(date, QTime(3, 0), kBerlin));
    EXPECT_EQ(milliseconds(hourRange(1)->durationMs), 1h);

    ASSERT_TRUE(isHourValid(3));
    EXPECT_EQ(hourRange(3)->startTimeMs, timestampMs(date, QTime(3, 0), kBerlin));

    EXPECT_EQ(milliseconds(model.dayRange().durationMs), 23h);
    expectHoursCoverDay();
}

TEST_F(DayHoursModelTest, hourRepeatedByDstEndCoversBothOccurrences)
{
    const QDate date(2026, 10, 25);
    setDay(date, kBerlin);

    for (int hour = 0; hour < kHoursPerDay; ++hour)
        EXPECT_TRUE(isHourValid(hour)) << "Hour " << hour;

    // The repeated hour starts at its first occurrence in the summer time and ends at 03:00 of
    // the winter time.
    ASSERT_TRUE(hourRange(2).has_value());
    EXPECT_EQ(offsetFromUtcS(hourRange(2)->startTimeMs, kBerlin), 2 * 3600);
    EXPECT_EQ(offsetFromUtcS(hourRange(2)->endTimeMs(), kBerlin), 1 * 3600);
    EXPECT_EQ(milliseconds(hourRange(2)->durationMs), 2h);

    EXPECT_EQ(milliseconds(model.dayRange().durationMs), 25h);
    expectHoursCoverDay();
}

TEST_F(DayHoursModelTest, lastHourEndsAtNextDayStart)
{
    // The next day starts at 01:00, since its midnight is skipped by the DST shift.
    const QDate date(2026, 9, 5);
    setDay(date, kSantiago);

    const qint64 nextDayStartMs = date.addDays(1).startOfDay(kSantiago).toMSecsSinceEpoch();
    ASSERT_EQ(nextDayStartMs, timestampMs(date.addDays(1), QTime(1, 0), kSantiago));

    ASSERT_TRUE(isHourValid(23));
    EXPECT_EQ(hourRange(23)->endTimeMs(), nextDayStartMs);
    EXPECT_EQ(milliseconds(hourRange(23)->durationMs), 1h);

    EXPECT_EQ(model.dayRange().endTimeMs(), nextDayStartMs);
    EXPECT_EQ(milliseconds(model.dayRange().durationMs), 24h);
    expectHoursCoverDay();
}

TEST_F(DayHoursModelTest, dayWithoutMidnightStartsAfterDstShift)
{
    const QDate date(2026, 9, 6);
    setDay(date, kSantiago);

    EXPECT_FALSE(isHourValid(0));

    EXPECT_EQ(model.dayRange().startTimeMs, timestampMs(date, QTime(1, 0), kSantiago));
    EXPECT_EQ(model.dayRange().endTimeMs(), timestampMs(date.addDays(1), QTime(0, 0), kSantiago));
    EXPECT_EQ(milliseconds(model.dayRange().durationMs), 23h);
    expectHoursCoverDay();
}

TEST_F(DayHoursModelTest, halfHourDstShift)
{
    const QDate date(2026, 10, 4);
    setDay(date, kLordHowe);

    // 02:00-02:30 is skipped, so the hour 2 is the half hour from 02:30 to 03:00.
    ASSERT_TRUE(isHourValid(2));
    EXPECT_EQ(hourRange(2)->startTimeMs, timestampMs(date, QTime(2, 30), kLordHowe));
    EXPECT_EQ(milliseconds(hourRange(2)->durationMs), 30min);

    EXPECT_EQ(milliseconds(model.dayRange().durationMs), 23h + 30min);
    expectHoursCoverDay();
}

} // namespace test
} // namespace nx::vms::client::core
