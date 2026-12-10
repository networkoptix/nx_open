// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>

#include <QtCore/QLocale>
#include <QtCore/QObject>
#include <QtGui/QColor>

#include <nx/vms/client/core/timeline/data/timeline_zoom_level.h>
#include <nx/utils/impl_ptr.h>

namespace nx::vms::client::core {
namespace timeline {

/**
 * Used by VideoScreen to format date/time strings with partial locale awareness.
 * 12-hour format AM/PM markers are forced to latin AM/PM.
 * RTL locale support is rudimentary in this implementation.
 */
class NX_VMS_CLIENT_CORE_API LabelFormatter: public QObject
{
    Q_OBJECT
    Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
    Q_PROPERTY(QLocale locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(bool amPm READ isAmPm NOTIFY localeChanged)
    Q_PROPERTY(bool rtl READ isRtl NOTIFY localeChanged)

    /**
     * One sample of every tick label kind, with the widest variable parts (every month name,
     * two-digit numbers, both AM and PM), to measure the maximum label size.
     */
    Q_PROPERTY(QStringList tickLabelSamples READ tickLabelSamples NOTIFY localeChanged)

public:
    explicit LabelFormatter(QObject* parent = nullptr);
    virtual ~LabelFormatter() override;

    /** Format time scale tick label. */
    Q_INVOKABLE QString tickLabel(qint64 timeMs, const QTimeZone& timeZone,
        TimelineZoomLevel::LevelType level) const;

    /** Format time marker inside current time window. Returns 2 or 3 lines. */
    Q_INVOKABLE QStringList timeMarkerLines(qint64 timeMs, const QTimeZone& timeZone) const;

    /** Format time marker outside current time window. */
    Q_INVOKABLE QString externalTimeMarker(qint64 timeMs, const QTimeZone& timeZone) const;

    /** Format time marker outside current time window. */
    Q_INVOKABLE QString windowHeader(qint64 startTimeMs, qint64 endTimeMs,
        const QTimeZone& timeZone) const;

    /** Format timestamp to display in the object details sheet. */
    Q_INVOKABLE QString objectTimestamp(qint64 timestampMs, const QTimeZone& timeZone) const;

    /** Format timestamp to display at the bottom of the video. */
    Q_INVOKABLE QString cameraTimestamp(qint64 timestampMs, const QTimeZone& timeZone) const;

    QLocale locale() const;
    void setLocale(QLocale value);

    bool isAmPm() const;
    bool isRtl() const;

    QStringList tickLabelSamples() const;

    static void registerQmlType();

signals:
    void localeChanged();

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace timeline
} // namespace nx::vms::client::core
