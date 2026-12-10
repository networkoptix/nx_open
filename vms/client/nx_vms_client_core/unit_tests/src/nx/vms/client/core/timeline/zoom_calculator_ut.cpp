// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <vector>

#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QTimeZone>

#include <nx/vms/client/core/timeline/utils/zoom_calculator.h>

namespace nx::vms::client::core::timeline {
namespace test {

using namespace std::chrono;

class ZoomCalculatorTest: public ::testing::Test
{
protected:
    void givenTimeZone(const QByteArray& ianaId)
    {
        timeZone = QTimeZone(ianaId);
        ASSERT_TRUE(timeZone.isValid()) << ianaId.toStdString();
        calculator.setTimeZone(timeZone);
    }

    void givenScaleLength(qreal value) { length = value; }

    // The spacings are given in time, and set in pixels when the window is set.
    void givenMinimumMinorSpacing(milliseconds spacing) { minimumMinorSpacing = spacing; }

    void givenMinimumMajorSpacing(milliseconds spacing) { minimumMajorSpacing = spacing; }

    void whenWindowIs(const QDateTime& start, const QDateTime& end)
    {
        const qint64 durationMs = start.msecsTo(end);
        const auto toPixels = [this, durationMs](milliseconds spacing)
        {
            return spacing.count() * length / durationMs;
        };

        calculator.setLength(length);
        calculator.setMinimumMinorSpacing(toPixels(minimumMinorSpacing));
        calculator.setMinimumMajorSpacing(toPixels(minimumMajorSpacing));
        calculator.setStartTimeMs(start.toMSecsSinceEpoch());
        calculator.setDurationMs(durationMs);
    }

    void thenMajorTicksAre(const QList<QDateTime>& expected) const
    {
        EXPECT_EQ(format(calculator.majorTicks()), format(expected));
    }

    void thenMinorTicksAre(const QList<QDateTime>& expected) const
    {
        EXPECT_EQ(format(calculator.minorTicks()), format(expected));
    }

    void thenTransitionTicksAre(const QList<QDateTime>& expected) const
    {
        EXPECT_EQ(format(calculator.transitionTicks()), format(expected));
    }

    void thenCollidingTicksAre(const QList<QDateTime>& expected) const
    {
        EXPECT_EQ(format(calculator.collidingTicks()), format(expected));
    }

    void thenNoTicksCollide() const { thenCollidingTicksAre({}); }

    void thenTickCountsAre(int majorCount, int minorCount) const
    {
        EXPECT_EQ(calculator.majorTicks().size(), majorCount);
        EXPECT_EQ(calculator.minorTicks().size(), minorCount);
    }

    void thenMajorTicksLevelIs(TimelineZoomLevel::LevelType expected) const
    {
        EXPECT_EQ(calculator.majorTicksLevel(), expected);
    }

    // Local date and time in the time zone of the calculator.
    QDateTime at(int year, int month, int day, int hour = 0, int minute = 0, int second = 0) const
    {
        return QDateTime(QDate(year, month, day), QTime(hour, minute, second), timeZone);
    }

private:
    std::string format(const QDateTime& dateTime) const
    {
        return dateTime.toTimeZone(timeZone).toString(u"yyyy-MM-dd HH:mm:ss").toStdString();
    }

    std::vector<std::string> format(const QList<QDateTime>& dateTimes) const
    {
        std::vector<std::string> result;
        for (const auto& dateTime: dateTimes)
            result.push_back(format(dateTime));
        return result;
    }

    std::vector<std::string> format(const QList<qint64>& ticks) const
    {
        std::vector<std::string> result;
        for (const qint64 tickMs: ticks)
            result.push_back(format(QDateTime::fromMSecsSinceEpoch(tickMs, timeZone)));
        return result;
    }

    QTimeZone timeZone{QTimeZone::UTC};
    qreal length = 1000;
    milliseconds minimumMinorSpacing{0};
    milliseconds minimumMajorSpacing{0};
    ZoomCalculator calculator;
};

TEST_F(ZoomCalculatorTest, majorTicksAreAtDensestLevelSatisfyingMajorSpacing)
{
    givenTimeZone("UTC");

    // The densest levels satisfying the spacings are 10 seconds for minor ticks and 1 minute for
    // major ticks, but the minor ticks are at the level preceding the major one.
    givenMinimumMinorSpacing(9600ms);
    givenMinimumMajorSpacing(48s);

    whenWindowIs(at(2024, 5, 1, 10, 0), at(2024, 5, 1, 10, 5));

    thenMajorTicksLevelIs(TimelineZoomLevel::Minutes);
    thenMajorTicksAre({at(2024, 5, 1, 10, 0),
        at(2024, 5, 1, 10, 1),
        at(2024, 5, 1, 10, 2),
        at(2024, 5, 1, 10, 3),
        at(2024, 5, 1, 10, 4),
        at(2024, 5, 1, 10, 5)});
    thenMinorTicksAre({at(2024, 5, 1, 10, 0, 30),
        at(2024, 5, 1, 10, 1, 30),
        at(2024, 5, 1, 10, 2, 30),
        at(2024, 5, 1, 10, 3, 30),
        at(2024, 5, 1, 10, 4, 30)});
    thenNoTicksCollide();
}

TEST_F(ZoomCalculatorTest, minorTicksAreAtLevelPrecedingMajorOne)
{
    givenTimeZone("UTC");

    // Minor ticks every 10 seconds would satisfy the minor spacing, but they are every minute,
    // at the level preceding the 5 minutes of the major ticks.
    givenMinimumMinorSpacing(10s);
    givenMinimumMajorSpacing(4min);

    whenWindowIs(at(2024, 5, 1, 10, 0), at(2024, 5, 1, 10, 15));

    thenMajorTicksLevelIs(TimelineZoomLevel::Minutes);
    thenMajorTicksAre({at(2024, 5, 1, 10, 0),
        at(2024, 5, 1, 10, 5),
        at(2024, 5, 1, 10, 10),
        at(2024, 5, 1, 10, 15)});
    thenMinorTicksAre({at(2024, 5, 1, 10, 1),
        at(2024, 5, 1, 10, 2),
        at(2024, 5, 1, 10, 3),
        at(2024, 5, 1, 10, 4),
        at(2024, 5, 1, 10, 6),
        at(2024, 5, 1, 10, 7),
        at(2024, 5, 1, 10, 8),
        at(2024, 5, 1, 10, 9),
        at(2024, 5, 1, 10, 11),
        at(2024, 5, 1, 10, 12),
        at(2024, 5, 1, 10, 13),
        at(2024, 5, 1, 10, 14)});
}

TEST_F(ZoomCalculatorTest, majorTicksAreAtLevelFollowingMinorOneIfMinorSpacingRequiresIt)
{
    givenTimeZone("UTC");

    // Major ticks every 10 seconds would satisfy the major spacing, but the minor spacing requires
    // minor ticks every minute, so the major ticks are every 5 minutes.
    givenMinimumMinorSpacing(50s);
    givenMinimumMajorSpacing(10s);

    whenWindowIs(at(2024, 5, 1, 10, 0), at(2024, 5, 1, 10, 10));

    thenMajorTicksAre({at(2024, 5, 1, 10, 0), at(2024, 5, 1, 10, 5), at(2024, 5, 1, 10, 10)});
    thenMinorTicksAre({at(2024, 5, 1, 10, 1),
        at(2024, 5, 1, 10, 2),
        at(2024, 5, 1, 10, 3),
        at(2024, 5, 1, 10, 4),
        at(2024, 5, 1, 10, 6),
        at(2024, 5, 1, 10, 7),
        at(2024, 5, 1, 10, 8),
        at(2024, 5, 1, 10, 9)});
}

TEST_F(ZoomCalculatorTest, majorTicksAreAtLevelFollowingMinorOneWithoutMajorSpacing)
{
    givenTimeZone("UTC");
    givenMinimumMinorSpacing(9s);

    whenWindowIs(at(2024, 5, 1, 10, 0), at(2024, 5, 1, 10, 1));

    thenMajorTicksLevelIs(TimelineZoomLevel::Seconds);
    thenMajorTicksAre(
        {at(2024, 5, 1, 10, 0, 0), at(2024, 5, 1, 10, 0, 30), at(2024, 5, 1, 10, 1, 0)});
    thenMinorTicksAre({at(2024, 5, 1, 10, 0, 10),
        at(2024, 5, 1, 10, 0, 20),
        at(2024, 5, 1, 10, 0, 40),
        at(2024, 5, 1, 10, 0, 50)});
}

TEST_F(ZoomCalculatorTest, levelsSparserThanCenturiesAreTenTimesSparserEach)
{
    givenTimeZone("UTC");

    // Sparser than the sparsest predefined level of 100 years.
    givenMinimumMinorSpacing(duration_cast<milliseconds>(years(150)));

    whenWindowIs(at(10000, 1, 1), at(15000, 1, 1));

    thenMajorTicksLevelIs(TimelineZoomLevel::Years);
    thenMajorTicksAre({at(10000, 1, 1)});
    thenMinorTicksAre(
        {at(11000, 1, 1), at(12000, 1, 1), at(13000, 1, 1), at(14000, 1, 1), at(15000, 1, 1)});
}

TEST_F(ZoomCalculatorTest, longScaleHasAllTicks)
{
    givenTimeZone("UTC");
    givenScaleLength(2400);
    givenMinimumMinorSpacing(432s); //< 12 pixels: minor ticks every 10 minutes.

    whenWindowIs(at(2024, 5, 1), at(2024, 5, 2));

    // Major ticks every 30 minutes, including both ends, and 2 minor ticks between each two.
    thenTickCountsAre(49, 96);
}

TEST_F(ZoomCalculatorTest, startsOfDaysAreTransitionTicks)
{
    givenTimeZone("UTC");
    givenMinimumMinorSpacing(2h); //< Minor ticks every 3 hours, major ticks every 6 hours.

    whenWindowIs(at(2024, 5, 1, 12), at(2024, 5, 2, 12));

    thenMajorTicksLevelIs(TimelineZoomLevel::Hours);
    thenMajorTicksAre({at(2024, 5, 1, 12),
        at(2024, 5, 1, 18),
        at(2024, 5, 2, 0),
        at(2024, 5, 2, 6),
        at(2024, 5, 2, 12)});
    thenTransitionTicksAre({at(2024, 5, 2, 0)});
}

TEST_F(ZoomCalculatorTest, laterOfCloseTicksIsColliding)
{
    // Clocks are turned forward from 3:00 to 4:00 on 2024-03-31, so the major ticks every
    // 3 hours are at 0:00, 4:00 (instead of 3:00, which doesn't exist) and 6:00. The ticks at
    // 4:00 and 6:00 are only 2 hours apart.
    givenTimeZone("Europe/Helsinki");
    givenMinimumMinorSpacing(30min);
    givenMinimumMajorSpacing(150min);

    whenWindowIs(at(2024, 3, 31, 0), at(2024, 3, 31, 12));

    thenCollidingTicksAre({at(2024, 3, 31, 6)});
}

TEST_F(ZoomCalculatorTest, transitionTickIsNotCollidingWithCloseEarlierTick)
{
    // Clocks are turned forward from 22:00 to 23:00 on 2019-03-30, so the major ticks every
    // 3 hours at 21:00 and at the start of the next day are only 2 hours apart.
    givenTimeZone("America/Godthab");
    givenMinimumMinorSpacing(30min);
    givenMinimumMajorSpacing(150min);

    whenWindowIs(at(2019, 3, 30, 18), at(2019, 3, 31, 6));

    thenMajorTicksAre({at(2019, 3, 30, 18),
        at(2019, 3, 30, 21),
        at(2019, 3, 31, 0),
        at(2019, 3, 31, 3),
        at(2019, 3, 31, 6)});
    thenTransitionTicksAre({at(2019, 3, 31, 0)});
    thenCollidingTicksAre({at(2019, 3, 30, 21)});
}

} // namespace test
} // namespace nx::vms::client::core::timeline
