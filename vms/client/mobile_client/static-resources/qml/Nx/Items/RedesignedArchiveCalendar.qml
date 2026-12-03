// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQml
import QtQuick.Window
import QtQuick.Controls

import Nx.Core

import nx.vms.client.core

import "private/RedesignedArchiveCalendar"

Pane
{
    id: control

    property real position: 0
    property var timeZone
    property ChunkProvider chunkProvider: null
    property var allCamerasPeriodStorage: null
    property bool horizontal: mainWindow.width > mainWindow.height
    property real maximumWidth: mainWindow.width
    // The height available to the calendar, without the safe area insets.
    property real maximumHeight: mainWindow.height

    // The user confirmed a period: the timeline should show it.
    signal periodPicked(real startTimeMs, real durationMs)
    // The user confirmed an exact time: the timeline should jump to it.
    signal positionPicked(real positionMs)
    signal closeClicked()

    function resetToCurrentPosition()
    {
        // The timer doesn't update the current time while the calendar is hidden.
        d.currentTimeMs = NxGlobals.syncNowMs()
        selection.reset()
        d.monthPickerVisible = false
        d.monthsCount = d.monthIndex(d.currentYear, d.currentMonth) + 1

        const date = d.dateFromPosition(control.position)
        d.showMonth(date.year, date.month)
        d.ui.resetScroll()
    }

    padding: 0

    implicitWidth: loader.implicitWidth
    implicitHeight: loader.implicitHeight

    background: Rectangle
    {
        // The portrait sheet has rounded top corners only.
        color: ColorTheme.colors.dark9
        radius: control.horizontal ? 0 : 10
        layer.enabled: true

        Rectangle
        {
            anchors.bottom: parent.bottom
            width: parent.width
            height: parent.radius
            color: parent.color
        }
    }

    Timer
    {
        // Keeps the current time up to date to highlight today and to disable the future. Fires
        // at minute boundaries, so a minute or an hour becomes available as soon as it starts.
        readonly property real kMinuteMs: 60 * 1000

        interval: kMinuteMs
        running: control.visible
        repeat: true
        triggeredOnStart: true

        onTriggered:
        {
            const nowMs = NxGlobals.syncNowMs()
            d.currentTimeMs = nowMs
            interval = kMinuteMs - nowMs % kMinuteMs
        }
    }

    CalendarSelection
    {
        id: selection
    }

    QtObject
    {
        id: d

        readonly property alias ui: loader.item

        readonly property int kMinYear: 1970

        property real currentTimeMs: NxGlobals.syncNowMs()

        // The month list shows the months from January of kMinYear to the current one. The count
        // is updated on reset only: a change of the list model resets the list position.
        property int monthsCount: 0
        property int shownIndex: 0
        readonly property int shownYear: kMinYear + Math.floor(shownIndex / 12)
        readonly property int shownMonth: shownIndex % 12 + 1

        property bool monthPickerVisible: false
        property int pickerYear: shownYear

        readonly property bool timePickerVisible: selection.type === CalendarSelection.Position

        // The time chosen by the wheel must not be in the future: the timeline would go live.
        readonly property bool canConfirm: !timePickerVisible || wheelPositionMs() <= currentTimeMs

        // The chosen day in the camera time zone as a QDate for the hours model. It is not a date
        // property: that would convert it to a local QDateTime and could change the day.
        readonly property var chosenDate: selection.dayChosen
            ? dateFromPosition(selection.day.startTimeMs).date
            : new Date(NaN)

        readonly property string headerText: monthPickerVisible
            ? String(pickerYear)
            : `${control.locale.standaloneMonthName(shownMonth - 1, Locale.LongFormat)} `
                + shownYear

        readonly property CalendarDate currentDate: dateFromPosition(currentTimeMs)
        readonly property int currentYear: currentDate.year
        readonly property int currentMonth: currentDate.month

        // Month picker state, months are counted from 0.
        readonly property int pickerActiveMonth: pickerYear === shownYear ? shownMonth - 1 : -1
        readonly property int pickerCurrentMonth: pickerYear === currentYear
            ? currentMonth - 1
            : -1
        readonly property int pickerLastMonth: pickerYear < currentYear ? 11 : currentMonth - 1

        // The header arrows are limited by the first supported month and the current month.
        readonly property bool canGoBack: monthPickerVisible
            ? pickerYear > kMinYear
            : shownIndex > 0
        readonly property bool canGoForward: monthPickerVisible
            ? pickerYear < currentYear
            : shownIndex < monthsCount - 1

        // The calendar date (year, month from 1, day) of the position in the camera time zone.
        function dateFromPosition(position)
        {
            return CalendarUtils.dateFromTimestamp(position, control.timeZone)
        }

        function dayClicked(dayRange)
        {
            // A click on another day after a single day completes the range, any other click
            // starts a new selection.
            if (selection.type === CalendarSelection.Day
                && dayRange.startTimeMs !== selection.day.startTimeMs)
            {
                selection.selectDayRange(selection.day, dayRange)
            }
            else
            {
                selection.selectDay(dayRange)
            }
        }

        function hourClicked(hour, hourRange)
        {
            // The second tap on the selected hour opens the time picker for the exact time.
            if (selection.type === CalendarSelection.Hour
                && hourRange.startTimeMs === selection.startTimeMs)
            {
                timeWheel.hour = hour
                timeWheel.minute = 0
                selection.selectPosition()
            }
            else
            {
                selection.selectHour(hourRange)
            }
        }

        function intervalClicked(interval)
        {
            const nowMs = NxGlobals.syncNowMs()
            const timeZone = control.timeZone

            let startMs = 0
            switch (interval)
            {
                case QuickIntervals.Last7Days:
                    startMs = CalendarUtils.addDays(nowMs, -7, timeZone)
                    break
                case QuickIntervals.Last14Days:
                    startMs = CalendarUtils.addDays(nowMs, -14, timeZone)
                    break
                case QuickIntervals.Last30Days:
                    startMs = CalendarUtils.addDays(nowMs, -30, timeZone)
                    break
                case QuickIntervals.Last3Months:
                    startMs = CalendarUtils.addMonths(nowMs, -3, timeZone)
                    break
                case QuickIntervals.Last12Months:
                    startMs = CalendarUtils.addMonths(nowMs, -12, timeZone)
                    break
                case QuickIntervals.MonthToDate:
                    startMs = CalendarUtils.startOfMonth(nowMs, 0, timeZone)
                    break
                case QuickIntervals.QuarterToDate:
                {
                    // Quarters start in months 1, 4, 7 and 10.
                    const monthsBack = (dateFromPosition(nowMs).month - 1) % 3
                    startMs = CalendarUtils.startOfMonth(nowMs, -monthsBack, timeZone)
                    break
                }
                case QuickIntervals.AllTime:
                    startMs = 0 //< The timeline limits it by the archive start.
                    break
            }

            selection.selectInterval(interval, startMs, nowMs)
            monthPickerVisible = false
            showMonth(currentYear, currentMonth)
        }

        // The position of the time chosen by the wheel in the chosen day.
        function wheelPositionMs()
        {
            return CalendarUtils.timeOfDayMs(
                selection.day.startTimeMs, timeWheel.hour, timeWheel.minute, control.timeZone)
        }

        function confirm()
        {
            switch (selection.type)
            {
                case CalendarSelection.None:
                    control.closeClicked()
                    break

                case CalendarSelection.Position:
                {
                    const positionMs = wheelPositionMs()
                    if (positionMs <= NxGlobals.syncNowMs())
                        control.positionPicked(positionMs)
                    break
                }

                default:
                    control.periodPicked(
                        selection.startTimeMs, selection.endTimeMs - selection.startTimeMs)
                    break
            }
        }

        function headerBackClicked()
        {
            if (!canGoBack)
                return

            if (monthPickerVisible)
                pickerYear = pickerYear - 1
            else
                scrollToMonth(shownIndex - 1)
        }

        function headerForwardClicked()
        {
            if (!canGoForward)
                return

            if (monthPickerVisible)
                pickerYear = pickerYear + 1
            else
                scrollToMonth(shownIndex + 1)
        }

        function headerLabelClicked()
        {
            pickerYear = shownYear
            monthPickerVisible = !monthPickerVisible
        }

        function monthClicked(month)
        {
            monthPickerVisible = false
            showMonth(pickerYear, month + 1)
        }

        function monthIndex(year, month)
        {
            return (year - kMinYear) * 12 + month - 1
        }

        // Shows the month at once, without the animation.
        function showMonth(year, month)
        {
            monthsAnimation.stop()
            shownIndex = Math.max(0, Math.min(monthIndex(year, month), monthsCount - 1))
            monthsList.positionViewAtIndex(shownIndex, ListView.Beginning)
        }

        // Scrolls the month list to the month with the animation.
        function scrollToMonth(index)
        {
            monthsAnimation.stop()
            shownIndex = index
            monthsAnimation.from = monthsList.contentY
            monthsList.positionViewAtIndex(index, ListView.Beginning)
            monthsAnimation.to = monthsList.contentY
            monthsAnimation.start()
        }
    }

    // The items shared by the layouts. Each layout places them with LayoutItemProxy, so they are
    // created once and keep their state when the layout changes on rotation.
    CalendarHeader
    {
        id: calendarHeader

        text: d.headerText
        backEnabled: d.canGoBack
        forwardEnabled: d.canGoForward

        onBackClicked: d.headerBackClicked()
        onForwardClicked: d.headerForwardClicked()
        onLabelClicked: d.headerLabelClicked()
    }

    MonthPicker
    {
        id: monthPicker

        year: d.pickerYear
        locale: control.locale
        activeMonth: d.pickerActiveMonth
        currentMonth: d.pickerCurrentMonth
        lastMonth: d.pickerLastMonth
        periodStorage: control.chunkProvider
        allCamerasPeriodStorage: control.allCamerasPeriodStorage

        Binding on timeZone
        {
            when: control.timeZone !== null && control.timeZone !== undefined
            value: control.timeZone
        }

        onMonthClicked: (month) => d.monthClicked(month)
    }

    HoursGrid
    {
        id: hoursGrid

        locale: control.locale
        date: d.chosenDate
        // Hours are available only when a single day is chosen. The disabled grid disables and
        // dims its cells.
        enabled: selection.dayChosen
        currentTimeMs: d.currentTimeMs
        selectionStartMs: selection.startTimeMs
        selectionEndMs: selection.endTimeMs
        periodStorage: control.chunkProvider
        allCamerasPeriodStorage: control.allCamerasPeriodStorage

        Binding on timeZone
        {
            when: control.timeZone !== null && control.timeZone !== undefined
            value: control.timeZone
        }

        onHourClicked: (hour, hourRange) => d.hourClicked(hour, hourRange)
    }

    TimeWheel
    {
        id: timeWheel

        amPmTime: hoursGrid.amPmTime
        locale: control.locale

        onTimeEdited: (hour, minute) =>
        {
            timeWheel.hour = hour
            timeWheel.minute = minute
        }
    }

    QuickIntervals
    {
        id: quickIntervals

        activeInterval: selection.interval
        onIntervalClicked: (interval) => d.intervalClicked(interval)
    }

    // The months swiped vertically, one page per month.
    ListView
    {
        id: monthsList

        implicitHeight: 6 * 44 + 5 * 8 //< Six rows of day cells with the MonthGrid row spacing.
        clip: true

        model: d.monthsCount
        interactive: d.ui?.monthSwipeAllowed ?? true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        snapMode: ListView.SnapOneItem

        delegate: MonthGrid
        {
            width: monthsList.width
            height: monthsList.height

            year: d.kMinYear + Math.floor(index / 12)
            month: index % 12 + 1
            locale: control.locale
            currentTimeMs: d.currentTimeMs
            selectionStartMs: selection.startTimeMs
            selectionEndMs: selection.endTimeMs
            periodStorage: control.chunkProvider
            allCamerasPeriodStorage: control.allCamerasPeriodStorage

            Binding on timeZone
            {
                when: control.timeZone !== null && control.timeZone !== undefined
                value: control.timeZone
            }

            onDayClicked: (dayRange) => d.dayClicked(dayRange)
        }

        onMovementStarted: monthsAnimation.stop()

        onMovementEnded:
        {
            const index = indexAt(contentX + width / 2, contentY + height / 2)
            if (index >= 0)
                d.shownIndex = index
        }

        // The pages follow the list height, so the shown month is positioned again when the
        // height changes, e.g. on rotation. Not on contentHeight: it changes while scrolling.
        onHeightChanged: positionViewAtIndex(d.shownIndex, ListView.Beginning)

        NumberAnimation
        {
            id: monthsAnimation

            target: monthsList
            property: "contentY"
            duration: 500
            easing.type: Easing.OutCubic
        }
    }

    Loader
    {
        id: loader
        sourceComponent: control.horizontal
            ? horizontalCalendarComponent
            : verticalCalendarComponent
    }

    Component
    {
        id: horizontalCalendarComponent

        HorizontalCalendar
        {
            monthPickerVisible: d.monthPickerVisible
            timePickerVisible: d.timePickerVisible
            canConfirm: d.canConfirm
            locale: control.locale
            headerItem: calendarHeader
            monthsListItem: monthsList
            monthPickerItem: monthPicker
            hoursGridItem: hoursGrid
            timeWheelItem: timeWheel
            quickIntervalsItem: quickIntervals
            maximumWidth: control.maximumWidth
            maximumHeight: control.maximumHeight
        }
    }

    Component
    {
        id: verticalCalendarComponent

        VerticalCalendar
        {
            monthPickerVisible: d.monthPickerVisible
            timePickerVisible: d.timePickerVisible
            canConfirm: d.canConfirm
            locale: control.locale
            headerItem: calendarHeader
            monthsListItem: monthsList
            monthPickerItem: monthPicker
            hoursGridItem: hoursGrid
            timeWheelItem: timeWheel
            quickIntervalsItem: quickIntervals
            maximumWidth: control.maximumWidth
            maximumHeight: control.maximumHeight
        }
    }

    Connections
    {
        target: d.ui

        function onCloseClicked()
        {
            control.closeClicked()
        }

        function onConfirmClicked()
        {
            d.confirm()
        }
    }
}
