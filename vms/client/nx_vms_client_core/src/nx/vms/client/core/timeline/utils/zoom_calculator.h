// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QTimeZone>

#include <nx/vms/client/core/timeline/data/timeline_zoom_level.h>
#include <nx/utils/impl_ptr.h>

// clang-format off

namespace nx::vms::client::core {
namespace timeline {

class NX_VMS_CLIENT_CORE_API ZoomCalculator: public QObject
{
    Q_OBJECT
    Q_PROPERTY(qint64 startTimeMs READ startTimeMs WRITE setStartTimeMs NOTIFY startTimeChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs WRITE setDurationMs NOTIFY durationChanged)

    /** Length of the time scale, in pixels. There are no ticks unless it's positive. */
    Q_PROPERTY(qreal length READ length WRITE setLength NOTIFY lengthChanged)

    /**
     * The minimum distances between minor ticks and between major ticks, in pixels. There are no
     * ticks unless the minor one is positive.
     */
    Q_PROPERTY(qreal minimumMinorSpacing READ minimumMinorSpacing
        WRITE setMinimumMinorSpacing NOTIFY minimumMinorSpacingChanged)
    Q_PROPERTY(qreal minimumMajorSpacing READ minimumMajorSpacing
        WRITE setMinimumMajorSpacing NOTIFY minimumMajorSpacingChanged)

    Q_PROPERTY(TimelineZoomLevel::LevelType majorTicksLevel READ majorTicksLevel
        NOTIFY majorTicksChanged)
    Q_PROPERTY(QList<qint64> majorTicks READ majorTicks NOTIFY majorTicksChanged)
    Q_PROPERTY(QList<qint64> minorTicks READ minorTicks NOTIFY minorTicksChanged)
    Q_PROPERTY(QList<qint64> transitionTicks READ transitionTicks NOTIFY transitionTicksChanged)

    /**
     * If two major ticks end up being closer to each other than `minimumMajorSpacing`, one is
     * added to `collidingTicks` and the other is not (either a transition or an earlier tick).
     * Only DST changes and historic time shifts can produce such collisions.
     */
    Q_PROPERTY(QList<qint64> collidingTicks READ collidingTicks NOTIFY collidingTicksChanged)

    Q_PROPERTY(QTimeZone timeZone READ timeZone WRITE setTimeZone NOTIFY timeZoneChanged)

public:
    explicit ZoomCalculator(QObject* parent = nullptr);
    virtual ~ZoomCalculator() override;

    qint64 startTimeMs() const;
    void setStartTimeMs(qint64 value);

    qint64 durationMs() const;
    void setDurationMs(qint64 value);

    qreal length() const;
    void setLength(qreal value);

    qreal minimumMinorSpacing() const;
    void setMinimumMinorSpacing(qreal value);

    qreal minimumMajorSpacing() const;
    void setMinimumMajorSpacing(qreal value);

    TimelineZoomLevel::LevelType majorTicksLevel() const;
    QList<qint64> majorTicks() const;

    QList<qint64> minorTicks() const;

    QList<qint64> transitionTicks() const;
    QList<qint64> collidingTicks() const;

    QTimeZone timeZone() const;
    void setTimeZone(const QTimeZone& value);

    static void registerQmlType();

signals:
    void startTimeChanged();
    void durationChanged();
    void lengthChanged();
    void minimumMinorSpacingChanged();
    void minimumMajorSpacingChanged();
    void majorTicksChanged();
    void minorTicksChanged();
    void transitionTicksChanged();
    void collidingTicksChanged();
    void timeZoneChanged();

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace timeline
} // namespace nx::vms::client::core
