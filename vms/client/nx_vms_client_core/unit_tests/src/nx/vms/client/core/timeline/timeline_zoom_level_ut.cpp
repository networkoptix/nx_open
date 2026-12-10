// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>

#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QTimeZone>

#include <nx/vms/client/core/timeline/data/timeline_zoom_level.h>

std::ostream& operator<<(std::ostream& stream, const QDateTime& dateTime)
{
    return stream << dateTime.toString().toStdString();
}

namespace nx::vms::client::core {
namespace test {

using namespace std::chrono;

static const QTimeZone kTestTimeZone("America/Los_Angeles");

TEST(TimelineZoomLevel, alignHoursNearTransition1)
{
    const auto tickStep = 3h;
    const QDate transitionDate(2025, 11, 2); //< Fall back from PDT to PST at 2:00am.
    const TimelineZoomLevel zoom{TimelineZoomLevel::Hours, milliseconds(tickStep).count()};

    const QDateTime startOfDay(transitionDate, QTime(0, 0), kTestTimeZone);

    // 0:00
    const qint64 aligned0 = zoom.alignTick(startOfDay.toMSecsSinceEpoch(), kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned0, kTestTimeZone),
        startOfDay);

    // First 1:00
    const qint64 aligned1 = zoom.alignTick(startOfDay.addDuration(1h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned1, kTestTimeZone),
        startOfDay);

    // Second 1:00
    const qint64 aligned1b = zoom.alignTick(startOfDay.addDuration(2h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned1b, kTestTimeZone),
        startOfDay);

    // 2:00
    const qint64 aligned2 = zoom.alignTick(startOfDay.addDuration(3h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned2, kTestTimeZone),
        startOfDay);

    // 3:00
    const qint64 aligned3 = zoom.alignTick(startOfDay.addDuration(4h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned3, kTestTimeZone),
        QDateTime(transitionDate, QTime(3, 0), kTestTimeZone));

    // 20:00
    const qint64 aligned20 = zoom.alignTick(startOfDay.addDuration(21h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned20, kTestTimeZone),
        QDateTime(transitionDate, QTime(18, 0), kTestTimeZone));

    // 21:00
    const qint64 aligned21 = zoom.alignTick(startOfDay.addDuration(22h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned21, kTestTimeZone),
        QDateTime(transitionDate, QTime(21, 0), kTestTimeZone));

    // 23:00
    const qint64 aligned23 = zoom.alignTick(startOfDay.addDuration(24h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned23, kTestTimeZone),
        QDateTime(transitionDate, QTime(21, 0), kTestTimeZone));
}

TEST(TimelineZoomLevel, alignHoursNearTransition2)
{
    const auto tickStep = 3h;
    const QDate transitionDate(2025, 3, 9); //< Spring forward from PST to PDT at 2:00am.
    const TimelineZoomLevel zoom{TimelineZoomLevel::Hours, milliseconds(tickStep).count()};

    const QDateTime startOfDay(transitionDate, QTime(0, 0), kTestTimeZone);

    // 0:00
    const qint64 aligned0 = zoom.alignTick(startOfDay.toMSecsSinceEpoch(), kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned0, kTestTimeZone),
        startOfDay);

    // 1:00
    const qint64 aligned1 = zoom.alignTick(startOfDay.addDuration(1h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned1, kTestTimeZone),
        startOfDay);

    // 3:00
    const qint64 aligned3 = zoom.alignTick(startOfDay.addDuration(2h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned3, kTestTimeZone),
        QDateTime(transitionDate, QTime(3, 0), kTestTimeZone));

    // 4:00
    const qint64 aligned4 = zoom.alignTick(startOfDay.addDuration(3h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned4, kTestTimeZone),
        QDateTime(transitionDate, QTime(3, 0), kTestTimeZone));

    // 20:00
    const qint64 aligned20 = zoom.alignTick(startOfDay.addDuration(19h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned20, kTestTimeZone),
        QDateTime(transitionDate, QTime(18, 0), kTestTimeZone));

    // 21:00
    const qint64 aligned21 = zoom.alignTick(startOfDay.addDuration(20h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned21, kTestTimeZone),
        QDateTime(transitionDate, QTime(21, 0), kTestTimeZone));

    // 23:00
    const qint64 aligned23 = zoom.alignTick(startOfDay.addDuration(22h).toMSecsSinceEpoch(),
        kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(aligned23, kTestTimeZone),
        QDateTime(transitionDate, QTime(21, 0), kTestTimeZone));
}

TEST(TimelineZoomLevel, nextStepNearTransition1)
{
    const auto tickStep = 6h;
    const QDate transitionDate(2025, 11, 2); //< Fall back from PDT to PST at 2:00am.
    const TimelineZoomLevel zoom{TimelineZoomLevel::Hours, milliseconds(tickStep).count()};

    const QDateTime startOfDay(transitionDate, QTime(0, 0), kTestTimeZone);

    qint64 next = zoom.nextTick(startOfDay.toMSecsSinceEpoch(), kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(6, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(12, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(18, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate.addDays(1), QTime(0, 0), kTestTimeZone));
}

TEST(TimelineZoomLevel, nextStepNearTransition2)
{
    const auto tickStep = 6h;
    const QDate transitionDate(2025, 3, 9); //< Spring forward from PST to PDT at 2:00am.
    const TimelineZoomLevel zoom{TimelineZoomLevel::Hours, milliseconds(tickStep).count()};

    const QDateTime startOfDay(transitionDate, QTime(0, 0), kTestTimeZone);

    qint64 next = zoom.nextTick(startOfDay.toMSecsSinceEpoch(), kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(6, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(12, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(18, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate.addDays(1), QTime(0, 0), kTestTimeZone));
}

TEST(TimelineZoomLevel, nextStepNearTransition3)
{
    const auto tickStep = 2h; //< To hit non-existant "2:00am"
    const QDate transitionDate(2025, 3, 9); //< Spring forward from PST to PDT at 2:00am.
    const TimelineZoomLevel zoom{TimelineZoomLevel::Hours, milliseconds(tickStep).count()};

    const QDateTime startOfDay(transitionDate, QTime(0, 0), kTestTimeZone);

    qint64 next = zoom.nextTick(startOfDay.toMSecsSinceEpoch(), kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(3, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(4, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(6, 0), kTestTimeZone));
}

TEST(TimelineZoomLevel, monotonousNextStepNearTransition1)
{
    const auto tickStep = 1h;
    const QDate transitionDate(2025, 11, 2); //< Fall back from PDT to PST at 2:00am.
    const TimelineZoomLevel zoom{TimelineZoomLevel::Hours, milliseconds(tickStep).count()};

    const QDateTime startOfDay(transitionDate, QTime(0, 0), kTestTimeZone);

    qint64 next = zoom.nextTick(startOfDay.toMSecsSinceEpoch(), kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        startOfDay.addDuration(1h));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        startOfDay.addDuration(2h));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(2, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(3, 0), kTestTimeZone));
}

TEST(TimelineZoomLevel, monotonousNextStepNearTransition2)
{
    const auto tickStep = 1h;
    const QDate transitionDate(2025, 3, 9); //< Spring forward from PST to PDT at 2:00am.
    const TimelineZoomLevel zoom{TimelineZoomLevel::Hours, milliseconds(tickStep).count()};

    const QDateTime startOfDay(transitionDate, QTime(0, 0), kTestTimeZone);

    qint64 next = zoom.nextTick(startOfDay.toMSecsSinceEpoch(), kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(1, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(3, 0), kTestTimeZone));

    next = zoom.nextTick(next, kTestTimeZone);
    EXPECT_EQ(QDateTime::fromMSecsSinceEpoch(next, kTestTimeZone),
        QDateTime(transitionDate, QTime(4, 0), kTestTimeZone));
}

TEST(TimelineZoomLevel, minimumTickLength)
{
    // The zoom levels used by the timeline.
    const QList<TimelineZoomLevel> levels{{TimelineZoomLevel::Milliseconds, 10},
        {TimelineZoomLevel::Milliseconds, 50},
        {TimelineZoomLevel::Milliseconds, 100},
        {TimelineZoomLevel::Milliseconds, 500},
        {TimelineZoomLevel::Seconds, milliseconds(1s).count()},
        {TimelineZoomLevel::Seconds, milliseconds(5s).count()},
        {TimelineZoomLevel::Seconds, milliseconds(10s).count()},
        {TimelineZoomLevel::Seconds, milliseconds(30s).count()},
        {TimelineZoomLevel::Minutes, milliseconds(1min).count()},
        {TimelineZoomLevel::Minutes, milliseconds(5min).count()},
        {TimelineZoomLevel::Minutes, milliseconds(10min).count()},
        {TimelineZoomLevel::Minutes, milliseconds(30min).count()},
        {TimelineZoomLevel::Hours, milliseconds(1h).count()},
        {TimelineZoomLevel::Hours, milliseconds(3h).count()},
        {TimelineZoomLevel::Hours, milliseconds(6h).count()},
        {TimelineZoomLevel::Hours, milliseconds(12h).count()},
        {TimelineZoomLevel::Days, 1},
        {TimelineZoomLevel::Days, 5},
        {TimelineZoomLevel::Days, 10},
        {TimelineZoomLevel::Months, 1},
        {TimelineZoomLevel::Months, 3},
        {TimelineZoomLevel::Months, 6},
        {TimelineZoomLevel::Years, 1},
        {TimelineZoomLevel::Years, 5},
        {TimelineZoomLevel::Years, 10},
        {TimelineZoomLevel::Years, 50},
        {TimelineZoomLevel::Years, 100}};

    // Ticks are walked from these times, across daylight saving time changes and short months.
    const QList<QDateTime> starts{
        QDateTime(QDate(2025, 3, 9), QTime(1, 0), kTestTimeZone), //< Spring forward at 2:00am.
        QDateTime(QDate(2025, 11, 2), QTime(0, 30), kTestTimeZone), //< Fall back at 2:00am.
        QDateTime(QDate(2024, 2, 20), QTime(0, 0), kTestTimeZone), //< Leap year February.
        QDateTime(QDate(2025, 2, 20), QTime(0, 0), kTestTimeZone)};

    static constexpr int kTickCount = 200;

    const auto offsetMs = [](qint64 timeMs)
    {
        return 1000ll
            * kTestTimeZone.offsetFromUtc(QDateTime::fromMSecsSinceEpoch(timeMs, QTimeZone::UTC));
    };

    for (const auto& level: levels)
    {
        for (const auto& start: starts)
        {
            qint64 tick = level.alignTick(start.toMSecsSinceEpoch(), kTestTimeZone);
            for (int i = 0; i < kTickCount; ++i)
            {
                const qint64 nextTick = level.nextTick(tick, kTestTimeZone);

                // A daylight saving time change can shorten an interval by the time shift.
                const qint64 dstShiftMs = std::max(0ll, offsetMs(nextTick) - offsetMs(tick));

                EXPECT_GE(nextTick - tick + dstShiftMs, level.minimumTickLength())
                    << "Level type " << level.type << ", interval " << level.interval
                    << ", tick at " << QDateTime::fromMSecsSinceEpoch(tick, kTestTimeZone);

                tick = nextTick;
            }
        }
    }
}

} // namespace test
} // namespace nx::vms::client::core
