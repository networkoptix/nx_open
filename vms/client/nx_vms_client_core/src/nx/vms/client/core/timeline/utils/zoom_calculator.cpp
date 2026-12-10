// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "zoom_calculator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

#include <QtQml/QtQml>

#include <nx/utils/log/assert.h>
#include <nx/utils/math/fuzzy.h>

namespace nx::vms::client::core {
namespace timeline {

namespace {

using namespace std::chrono;

static const std::vector<TimelineZoomLevel> kZoomLevels =
    []()
    {
        std::vector<TimelineZoomLevel> result;
        result.push_back({TimelineZoomLevel::Milliseconds, 10});
        result.push_back({TimelineZoomLevel::Milliseconds, 50});
        result.push_back({TimelineZoomLevel::Milliseconds, 100});
        result.push_back({TimelineZoomLevel::Milliseconds, 500});
        result.push_back({TimelineZoomLevel::Seconds, milliseconds(1s).count()});
        result.push_back({TimelineZoomLevel::Seconds, milliseconds(5s).count()});
        result.push_back({TimelineZoomLevel::Seconds, milliseconds(10s).count()});
        result.push_back({TimelineZoomLevel::Seconds, milliseconds(30s).count()});
        result.push_back({TimelineZoomLevel::Minutes, milliseconds(1min).count()});
        result.push_back({TimelineZoomLevel::Minutes, milliseconds(5min).count()});
        result.push_back({TimelineZoomLevel::Minutes, milliseconds(10min).count()});
        result.push_back({TimelineZoomLevel::Minutes, milliseconds(30min).count()});
        result.push_back({TimelineZoomLevel::Hours, milliseconds(1h).count()});
        result.push_back({TimelineZoomLevel::Hours, milliseconds(3h).count()});
        result.push_back({TimelineZoomLevel::Hours, milliseconds(6h).count()});
        result.push_back({TimelineZoomLevel::Hours, milliseconds(12h).count()});
        result.push_back({TimelineZoomLevel::Days, 1});
        result.push_back({TimelineZoomLevel::Days, 5});
        result.push_back({TimelineZoomLevel::Days, 10});
        result.push_back({TimelineZoomLevel::Months, 1});
        result.push_back({TimelineZoomLevel::Months, 3});
        result.push_back({TimelineZoomLevel::Months, 6});
        result.push_back({TimelineZoomLevel::Years, 1});
        result.push_back({TimelineZoomLevel::Years, 5});
        result.push_back({TimelineZoomLevel::Years, 10});
        result.push_back({TimelineZoomLevel::Years, 50});
        result.push_back({TimelineZoomLevel::Years, 100});
        return result;
    }();

bool isTransition(qint64 timestampMs, TimelineZoomLevel::LevelType zoom, const QTimeZone& tz)
{
    const auto dt = QDateTime::fromMSecsSinceEpoch(timestampMs, tz);
    switch (zoom)
    {
        case TimelineZoomLevel::Milliseconds:
            return dt.time().msec() == 0;

        case TimelineZoomLevel::Seconds:
            return dt.time().second() == 0;

        case TimelineZoomLevel::Minutes:
        case TimelineZoomLevel::Hours:
            return dt == dt.date().startOfDay(tz);

        case TimelineZoomLevel::Days:
            return dt.date().day() == 1;

        case TimelineZoomLevel::Months:
            return dt.date().month() == 1;

        case TimelineZoomLevel::Years:
            return false;
    }

    NX_ASSERT(false, "Unknown zoom level %1", zoom);
    return false;
}

// Returns a virtual index of a zoom level from kZoomLevels or a further level extrapolated by
// multiplying its interval by 10 each step.
int virtualIndexOfDensestZoomLevel(qreal minimumSpacingMs)
{
    const auto it = std::lower_bound(kZoomLevels.cbegin(),
        kZoomLevels.cend(),
        minimumSpacingMs,
        [](const TimelineZoomLevel& left, qreal rightMs)
        { return left.minimumTickLength() < rightMs; });

    if (it != kZoomLevels.end())
        return (int) (it - kZoomLevels.cbegin());

    TimelineZoomLevel level = kZoomLevels.back();
    int index = (int) (it - kZoomLevels.cbegin() - 1);

    do
    {
        level.interval *= 10;
        ++index;
    } while (minimumSpacingMs > level.minimumTickLength());

    return index;
}

TimelineZoomLevel zoomLevelAt(int virtualIndex)
{
    if (virtualIndex < (int) kZoomLevels.size())
        return kZoomLevels[virtualIndex];

    const qint64 power = virtualIndex - (int) kZoomLevels.size() + 1;
    auto level = kZoomLevels.back();
    level.interval *= (qint64) std::pow(10ll, power);
    return level;
}

} // namespace

struct ZoomCalculator::Private
{
    ZoomCalculator* const q;

    QTimeZone timeZone{QTimeZone::LocalTime};

    qint64 startTimeMs{0};
    qint64 durationMs{60 * 60 * 1000};
    qreal length{0};
    qreal minimumMinorSpacing{0};
    qreal minimumMajorSpacing{0};

    TimelineZoomLevel::LevelType majorTicksLevel{};
    QList<qint64> majorTicks; //< Including transition ticks.

    QList<qint64> minorTicks;
    QList<qint64> transitionTicks;
    QList<qint64> collidingTicks;

    // A safety limit for absurd input, e.g. a nearly zero minimum minor spacing.
    static constexpr qreal kMaximumTickCount = 1000;

    void update();
};

// ------------------------------------------------------------------------------------------------
// ZoomCalculator

ZoomCalculator::ZoomCalculator(QObject* parent):
    QObject(parent),
    d(new Private{.q = this})
{
    d->update();
}

ZoomCalculator::~ZoomCalculator()
{
    // Required here for forward-declared scoped pointer destruction.
}

qint64 ZoomCalculator::startTimeMs() const
{
    return d->startTimeMs;
}

void ZoomCalculator::setStartTimeMs(qint64 value)
{
    if (d->startTimeMs == value)
        return;

    d->startTimeMs = value;
    emit startTimeChanged();

    d->update();
}

qint64 ZoomCalculator::durationMs() const
{
    return d->durationMs;
}

void ZoomCalculator::setDurationMs(qint64 value)
{
    if (d->durationMs == value)
        return;

    d->durationMs = value;
    emit durationChanged();

    d->update();
}

qreal ZoomCalculator::length() const
{
    return d->length;
}

void ZoomCalculator::setLength(qreal value)
{
    if (qFuzzyEquals(d->length, value))
        return;

    d->length = value;
    emit lengthChanged();

    d->update();
}

qreal ZoomCalculator::minimumMinorSpacing() const
{
    return d->minimumMinorSpacing;
}

void ZoomCalculator::setMinimumMinorSpacing(qreal value)
{
    if (qFuzzyEquals(d->minimumMinorSpacing, value))
        return;

    d->minimumMinorSpacing = value;
    emit minimumMinorSpacingChanged();

    d->update();
}

qreal ZoomCalculator::minimumMajorSpacing() const
{
    return d->minimumMajorSpacing;
}

void ZoomCalculator::setMinimumMajorSpacing(qreal value)
{
    if (qFuzzyEquals(d->minimumMajorSpacing, value))
        return;

    d->minimumMajorSpacing = value;
    emit minimumMajorSpacingChanged();

    d->update();
}

TimelineZoomLevel::LevelType ZoomCalculator::majorTicksLevel() const
{
    return d->majorTicksLevel;
}

QList<qint64> ZoomCalculator::majorTicks() const
{
    return d->majorTicks;
}

QList<qint64> ZoomCalculator::minorTicks() const
{
    return d->minorTicks;
}

QList<qint64> ZoomCalculator::transitionTicks() const
{
    return d->transitionTicks;
}

QList<qint64> ZoomCalculator::collidingTicks() const
{
    return d->collidingTicks;
}

QTimeZone ZoomCalculator::timeZone() const
{
    return d->timeZone;
}

void ZoomCalculator::setTimeZone(const QTimeZone& value)
{
    if (d->timeZone == value)
        return;

    d->timeZone = value;
    emit timeZoneChanged();

    d->update();
}

void ZoomCalculator::registerQmlType()
{
    qmlRegisterType<ZoomCalculator>("nx.vms.client.core.timeline", 1, 0, "ZoomCalculator");
}

// ------------------------------------------------------------------------------------------------
// ZoomCalculator::Private

void ZoomCalculator::Private::update()
{
    // There are at most `length / minimumMinorSpacing` minor ticks, whatever the time window.
    const bool valid =
        length > 0 && minimumMinorSpacing > 0 && length / minimumMinorSpacing <= kMaximumTickCount;

    if (!valid)
    {
        if (!transitionTicks.empty())
        {
            transitionTicks = {};
            emit q->transitionTicksChanged();
        }

        if (!majorTicks.empty())
        {
            majorTicks = {};
            emit q->majorTicksChanged();
        }

        if (!collidingTicks.empty())
        {
            collidingTicks = {};
            emit q->collidingTicksChanged();
        }

        if (!minorTicks.empty())
        {
            minorTicks = {};
            emit q->minorTicksChanged();
        }

        return;
    }

    const qreal millisecondsPerPixel = durationMs / length;
    const qreal minimumMinorSpacingMs = minimumMinorSpacing * millisecondsPerPixel;
    const qreal minimumMajorSpacingMs = minimumMajorSpacing * millisecondsPerPixel;

    const int minorIndex = std::max(
        virtualIndexOfDensestZoomLevel(std::min(minimumMinorSpacingMs, (qreal) durationMs)),
        virtualIndexOfDensestZoomLevel(std::min(minimumMajorSpacingMs, (qreal) durationMs)) - 1);

    const int majorIndex = minorIndex + 1;

    const auto minorZoomLevel = zoomLevelAt(minorIndex);
    const auto majorZoomLevel = zoomLevelAt(majorIndex);

    QList<qint64> newMajorTicks;
    QList<qint64> newMinorTicks;
    QList<qint64> newTransitionTicks;
    QList<qint64> newCollidingTicks;

    // The last major tick which is not colliding.
    std::optional<qint64> keptTickMs;
    bool keptTickIsTransition = false;

    qint64 previousMinorTickMs = minorZoomLevel.alignTick(startTimeMs, timeZone);
    qint64 previousMajorTickMs = majorZoomLevel.alignTick(startTimeMs, timeZone);

    auto minorTickMs = previousMinorTickMs == startTimeMs
        ? previousMinorTickMs
        : minorZoomLevel.nextTick(previousMinorTickMs, timeZone);

    auto majorTickMs = previousMajorTickMs == startTimeMs
        ? previousMajorTickMs
        : majorZoomLevel.nextTick(previousMajorTickMs, timeZone);

    const auto endTimeMs = startTimeMs + durationMs;
    while (minorTickMs <= endTimeMs)
    {
        if (minorTickMs < majorTickMs)
        {
            newMinorTicks.push_back(minorTickMs);
        }
        else
        {
            const bool isTransitionTick = isTransition(majorTickMs, majorZoomLevel.type, timeZone);
            if (isTransitionTick)
                newTransitionTicks.push_back(majorTickMs);

            newMajorTicks.push_back(majorTickMs);

            if (keptTickMs && majorTickMs - *keptTickMs < minimumMajorSpacingMs)
            {
                if (isTransitionTick && !keptTickIsTransition)
                {
                    newCollidingTicks.push_back(*keptTickMs);
                    keptTickMs = majorTickMs;
                    keptTickIsTransition = true;
                }
                else
                {
                    newCollidingTicks.push_back(majorTickMs);
                }
            }
            else
            {
                keptTickMs = majorTickMs;
                keptTickIsTransition = isTransitionTick;
            }
            minorTickMs = majorTickMs;

            previousMajorTickMs = majorTickMs;
            majorTickMs = majorZoomLevel.nextTick(previousMajorTickMs, timeZone);
        }

        previousMinorTickMs = minorTickMs;
        minorTickMs = minorZoomLevel.nextTick(previousMinorTickMs, timeZone);
    }

    if (transitionTicks != newTransitionTicks)
    {
        transitionTicks = newTransitionTicks;
        emit q->transitionTicksChanged();
    }

    if (majorTicks != newMajorTicks || majorTicksLevel != majorZoomLevel.type)
    {
        majorTicks = newMajorTicks;
        majorTicksLevel = majorZoomLevel.type;
        emit q->majorTicksChanged();
    }

    if (collidingTicks != newCollidingTicks)
    {
        collidingTicks = newCollidingTicks;
        emit q->collidingTicksChanged();
    }

    if (minorTicks != newMinorTicks)
    {
        minorTicks = newMinorTicks;
        emit q->minorTicksChanged();
    }
}

} // namespace timeline
} // namespace nx::vms::client::core
