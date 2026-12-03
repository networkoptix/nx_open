// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQml

// The calendar selection: its type and the properties relevant to that type. The properties are
// changed by the select functions only.
QtObject
{
    id: selection

    enum Type
    {
        None,
        Day,
        DayRange,
        Hour,
        Position, //< An hour with the time picker opened for the exact time in it.
        Interval
    }

    property int type: CalendarSelection.None

    // The selected period, the end is exclusive. Negative values mean no selection.
    property real startTimeMs: -1
    property real endTimeMs: -1

    // The time period of the chosen day for Day, Hour and Position, null otherwise.
    property var day: null

    // The quick interval for Interval, QuickIntervals.None otherwise.
    property int interval: QuickIntervals.None

    // The hours of the day can be picked when the selection is within a single day.
    readonly property bool dayChosen: type === CalendarSelection.Day
        || type === CalendarSelection.Hour
        || type === CalendarSelection.Position

    function reset()
    {
        setValues(CalendarSelection.None, -1, -1, null, QuickIntervals.None)
    }

    function selectDay(dayRange)
    {
        setValues(CalendarSelection.Day, dayRange.startTimeMs, dayRange.endTimeMs, dayRange,
            QuickIntervals.None)
    }

    // The range from the first to the last of the days, the days can go in any order.
    function selectDayRange(firstDayRange, lastDayRange)
    {
        setValues(CalendarSelection.DayRange,
            Math.min(firstDayRange.startTimeMs, lastDayRange.startTimeMs),
            Math.max(firstDayRange.endTimeMs, lastDayRange.endTimeMs),
            null,
            QuickIntervals.None)
    }

    // An hour of the chosen day.
    function selectHour(hourRange)
    {
        setValues(CalendarSelection.Hour, hourRange.startTimeMs, hourRange.endTimeMs, day,
            QuickIntervals.None)
    }

    // Opens the time picker in the selected hour, the period stays the same.
    function selectPosition()
    {
        setValues(CalendarSelection.Position, startTimeMs, endTimeMs, day, QuickIntervals.None)
    }

    function selectInterval(quickInterval, intervalStartMs, intervalEndMs)
    {
        setValues(CalendarSelection.Interval, intervalStartMs, intervalEndMs, null, quickInterval)
    }

    function setValues(newType, newStartTimeMs, newEndTimeMs, newDay, newInterval)
    {
        startTimeMs = newStartTimeMs
        endTimeMs = newEndTimeMs
        interval = newInterval

        // The bindings must not see a type with a chosen day while the day is null: the day is
        // set before the type, and cleared after it.
        if (newDay)
        {
            day = newDay
            type = newType
        }
        else
        {
            type = newType
            day = newDay
        }
    }
}
