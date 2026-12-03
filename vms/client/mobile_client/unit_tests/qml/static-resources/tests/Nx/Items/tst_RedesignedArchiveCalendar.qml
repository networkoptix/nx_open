// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Core
import Nx.Items
import Nx.Test

import nx.vms.client.core

ControlTestCase
{
    id: test

    name: "Nx.Items.RedesignedArchiveCalendar"

    component: RedesignedArchiveCalendar
    {
        horizontal: true
        timeZone: localTimeZone.timeZone
    }
    spiedSignals: ["periodPicked", "positionPicked", "closeClicked"]

    // The horizontal calendar is wider than the default test window.
    width: 600

    // QuickIntervals.None: the private types of the calendar are not available here.
    readonly property int kNoInterval: 0

    // Gives the local time zone: the expected values are computed with the local getters of JS
    // Date, which use the same time zone.
    CalendarModel
    {
        id: localTimeZone
    }

    function test_showsMonthOfPosition()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        compare(d.shownYear, 2024)
        compare(d.shownMonth, 6)
        verify(d.headerText.endsWith("2024"))
        verify(d.canGoBack)
        verify(d.canGoForward)

        const list = findById("monthsList")
        tryVerify(() => list.itemAtIndex(d.shownIndex)?.month === 6)
        tryVerify(() => shownListIndex() === d.shownIndex)
    }

    function test_monthsEndAtCurrentMonth()
    {
        const now = new Date()
        showPosition(now.getTime())

        const d = findById("d")
        compare(d.monthsCount, (now.getFullYear() - 1970) * 12 + now.getMonth() + 1)
        compare(d.shownIndex, d.monthsCount - 1)
        verify(!d.canGoForward)

        findById("calendarHeader").forwardClicked()
        compare(d.shownIndex, d.monthsCount - 1)
    }

    function test_monthsStartAtJanuary1970()
    {
        showPosition(localTime(1970, 1, 15, 12))

        const d = findById("d")
        compare(d.shownIndex, 0)
        verify(!d.canGoBack)

        findById("calendarHeader").backClicked()
        compare(d.shownIndex, 0)
    }

    function test_headerArrowsSwitchMonth()
    {
        showPosition(localTime(2024, 1, 15, 12))

        const d = findById("d")
        const header = findById("calendarHeader")

        header.backClicked()
        compare(d.shownYear, 2023)
        compare(d.shownMonth, 12)

        header.forwardClicked()
        header.forwardClicked()
        compare(d.shownYear, 2024)
        compare(d.shownMonth, 2)

        // The list is scrolled to the shown month with the animation.
        tryVerify(() => shownListIndex() === d.shownIndex)
    }

    function test_monthPicker()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        const header = findById("calendarHeader")

        header.labelClicked()
        verify(d.monthPickerVisible)
        compare(d.headerText, "2024")
        compare(d.pickerYear, 2024)
        compare(d.pickerActiveMonth, 5)

        header.backClicked()
        compare(d.pickerYear, 2023)
        compare(d.pickerActiveMonth, -1)

        findById("monthPicker").monthClicked(2) //< Months are counted from 0 in the picker.
        verify(!d.monthPickerVisible)
        compare(d.shownYear, 2023)
        compare(d.shownMonth, 3)
    }

    function test_monthPickerIsLimitedByCurrentYear()
    {
        const now = new Date()
        showPosition(now.getTime())

        const d = findById("d")
        findById("calendarHeader").labelClicked()
        compare(d.pickerYear, now.getFullYear())
        compare(d.pickerLastMonth, now.getMonth())
        verify(!d.canGoForward)
    }

    function test_dayClick()
    {
        showPosition(localTime(2024, 6, 15, 12))

        findById("d").dayClicked(dayRange(2024, 6, 10))
        compareSelection(localTime(2024, 6, 10), localTime(2024, 6, 11))

        const selection = findById("selection")
        verify(selection.dayChosen)
        compare(selection.day.startTimeMs, localTime(2024, 6, 10))
        compare(selection.interval, kNoInterval)
        verify(findById("hoursGrid").enabled)
    }

    function test_dayCellClick()
    {
        showPosition(localTime(2024, 6, 15, 12))

        // The cells are positioned on polish, and the mouse is clicked at their position.
        verify(waitForPolish(Window.window))

        const d = findById("d")
        tryVerify(() => shownListIndex() === d.shownIndex)

        const month = findById("monthsList").itemAtIndex(d.shownIndex)
        const cell = Array.from(findById("grid", month).children)
            .find(item => item.dayRange?.startTimeMs === localTime(2024, 6, 15))
        verify(cell, "No cell of the day")

        mouseClick(cell)
        compareSelection(localTime(2024, 6, 15), localTime(2024, 6, 16))
    }

    function test_selectionIsShownInGrids()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        d.dayClicked(dayRange(2024, 6, 10))

        const list = findById("monthsList")
        tryVerify(() => !!list.itemAtIndex(d.shownIndex))
        const month = list.itemAtIndex(d.shownIndex)
        compare(month.selectionStartMs, localTime(2024, 6, 10))
        compare(month.selectionEndMs, localTime(2024, 6, 11))

        const hoursGrid = findById("hoursGrid")
        compare(hoursGrid.selectionStartMs, localTime(2024, 6, 10))
        compare(hoursGrid.selectionEndMs, localTime(2024, 6, 11))
    }

    function test_sameDayClickKeepsDay()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        d.dayClicked(dayRange(2024, 6, 10))
        d.dayClicked(dayRange(2024, 6, 10))

        compareSelection(localTime(2024, 6, 10), localTime(2024, 6, 11))
        verify(findById("selection").dayChosen)
    }

    function test_dayRange()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        const selection = findById("selection")

        // The days of the range can be clicked in any order.
        d.dayClicked(dayRange(2024, 6, 20))
        d.dayClicked(dayRange(2024, 6, 10))
        compareSelection(localTime(2024, 6, 10), localTime(2024, 6, 21))
        verify(!selection.dayChosen)
        compare(selection.day, null)
        verify(!findById("hoursGrid").enabled)

        // The next click starts a new selection.
        d.dayClicked(dayRange(2024, 6, 12))
        compareSelection(localTime(2024, 6, 12), localTime(2024, 6, 13))
        verify(selection.dayChosen)
    }

    function test_hourAndTimePicker()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        const selection = findById("selection")
        const timeWheel = findById("timeWheel")

        d.dayClicked(dayRange(2024, 6, 10))
        d.hourClicked(10, hourRange(2024, 6, 10, 10))
        compareSelection(localTime(2024, 6, 10, 10), localTime(2024, 6, 10, 11))
        verify(selection.dayChosen)
        verify(!d.timePickerVisible)

        // Another hour is selected instead.
        d.hourClicked(9, hourRange(2024, 6, 10, 9))
        compareSelection(localTime(2024, 6, 10, 9), localTime(2024, 6, 10, 10))
        verify(!d.timePickerVisible)

        // The second tap on the selected hour opens the time picker, the period stays the same.
        d.hourClicked(9, hourRange(2024, 6, 10, 9))
        verify(d.timePickerVisible)
        verify(findById("loader").item.timePickerVisible)
        compare(timeWheel.hour, 9)
        compare(timeWheel.minute, 0)
        compareSelection(localTime(2024, 6, 10, 9), localTime(2024, 6, 10, 10))
        compare(selection.day.startTimeMs, localTime(2024, 6, 10))

        // A day click closes the time picker.
        d.dayClicked(dayRange(2024, 6, 11))
        verify(!d.timePickerVisible)
        compareSelection(localTime(2024, 6, 11), localTime(2024, 6, 12))
    }

    function test_confirmPeriod()
    {
        showPosition(localTime(2024, 6, 15, 12))

        findById("d").dayClicked(dayRange(2024, 6, 10))
        findById("loader").item.confirmClicked()

        const spy = signalSpy("periodPicked")
        compare(spy.count, 1)
        compare(spy.signalArguments[0][0], localTime(2024, 6, 10))
        compare(spy.signalArguments[0][1], localTime(2024, 6, 11) - localTime(2024, 6, 10))
        compare(signalSpy("positionPicked").count, 0)
        compare(signalSpy("closeClicked").count, 0)
    }

    function test_confirmWithoutSelectionCloses()
    {
        showPosition(localTime(2024, 6, 15, 12))

        findById("loader").item.confirmClicked()

        compare(signalSpy("closeClicked").count, 1)
        compare(signalSpy("periodPicked").count, 0)
        compare(signalSpy("positionPicked").count, 0)
    }

    function test_closeClicked()
    {
        findById("loader").item.closeClicked()
        compare(signalSpy("closeClicked").count, 1)
    }

    function test_confirmPosition()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        d.dayClicked(dayRange(2024, 6, 10))
        d.hourClicked(10, hourRange(2024, 6, 10, 10))
        d.hourClicked(10, hourRange(2024, 6, 10, 10))
        findById("timeWheel").minute = 30
        verify(d.canConfirm)

        findById("loader").item.confirmClicked()

        const spy = signalSpy("positionPicked")
        compare(spy.count, 1)
        compare(spy.signalArguments[0][0], localTime(2024, 6, 10, 10, 30))
        compare(signalSpy("periodPicked").count, 0)
    }

    function test_futurePositionIsNotConfirmed()
    {
        const now = new Date()
        if (now.getHours() === 23 && now.getMinutes() === 59)
            skip("No future minute is left today")

        showPosition(now.getTime())

        const year = now.getFullYear()
        const month = now.getMonth() + 1
        const day = now.getDate()

        const d = findById("d")
        d.dayClicked(dayRange(year, month, day))
        d.hourClicked(23, hourRange(year, month, day, 23))
        d.hourClicked(23, hourRange(year, month, day, 23))
        findById("timeWheel").minute = 59
        verify(!d.canConfirm)

        findById("loader").item.confirmClicked()

        compare(signalSpy("positionPicked").count, 0)
        compare(signalSpy("periodPicked").count, 0)
        compare(signalSpy("closeClicked").count, 0)
    }

    function test_quickInterval_data()
    {
        return [
            {tag: "Last 7 days", expectedStart: (end) => addDays(end, -7)},
            {tag: "Last 30 days", expectedStart: (end) => addDays(end, -30)},
            {tag: "Month to date",
                expectedStart: (end) => new Date(end.getFullYear(), end.getMonth(), 1)},
            {tag: "Quarter to date",
                expectedStart: (end) => new Date(
                    end.getFullYear(), end.getMonth() - end.getMonth() % 3, 1)},
            {tag: "All time", expectedStart: (end) => new Date(0)},
        ]
    }

    function test_quickInterval(data)
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        const selection = findById("selection")
        const interval = quickInterval(data.tag)

        findById("calendarHeader").labelClicked()
        findById("quickIntervals").intervalClicked(interval)

        compare(selection.interval, interval)
        compare(findById("quickIntervals").activeInterval, interval)
        verify(!selection.dayChosen)
        const expectedStart = data.expectedStart(new Date(selection.endTimeMs))
        compare(selection.startTimeMs, expectedStart.getTime())
        verify(Math.abs(selection.endTimeMs - Date.now()) < 60 * 1000)

        // The calendar shows the current month.
        verify(!d.monthPickerVisible)
        compare(d.shownIndex, d.monthsCount - 1)
    }

    function test_dayClickResetsQuickInterval()
    {
        showPosition(localTime(2024, 6, 15, 12))

        findById("quickIntervals").intervalClicked(quickInterval("Last 7 days"))
        findById("d").dayClicked(dayRange(2024, 6, 10))

        compare(findById("selection").interval, kNoInterval)
        compare(findById("quickIntervals").activeInterval, kNoInterval)
        compareSelection(localTime(2024, 6, 10), localTime(2024, 6, 11))
    }

    function test_resetClearsSelection()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        d.dayClicked(dayRange(2024, 6, 10))
        d.hourClicked(10, hourRange(2024, 6, 10, 10))
        d.hourClicked(10, hourRange(2024, 6, 10, 10))
        findById("calendarHeader").labelClicked()

        control.resetToCurrentPosition()

        const selection = findById("selection")
        compareSelection(-1, -1)
        compare(selection.day, null)
        verify(!selection.dayChosen)
        verify(!d.timePickerVisible)
        verify(!d.monthPickerVisible)
    }

    function test_monthSwipe()
    {
        const list = findById("monthsList")
        verify(list.interactive)

        // The portrait sheet gives the vertical swipe to its content, which doesn't fit here.
        control.horizontal = false
        verify(!findById("loader").item.monthSwipeAllowed)
        verify(!list.interactive)

        control.horizontal = true
        verify(list.interactive)
    }

    function test_layoutChangeKeepsMonth()
    {
        showPosition(localTime(2024, 6, 15, 12))

        const d = findById("d")
        d.dayClicked(dayRange(2024, 6, 10))
        control.horizontal = false

        compare(d.shownYear, 2024)
        compare(d.shownMonth, 6)
        compareSelection(localTime(2024, 6, 10), localTime(2024, 6, 11))
        tryVerify(() => shownMonthAligned())

        // The landscape list gets its height after the layout polish.
        control.horizontal = true
        tryVerify(() => shownMonthAligned())
        compare(d.shownMonth, 6)
    }

    function test_monthSwipeWithFractionalHeight()
    {
        showPosition(localTime(2024, 6, 15, 12))

        // The landscape layout gives such a height in a window lower than 360 px.
        const list = findById("monthsList")
        list.height = 300.4
        verify(waitForPolish(Window.window))

        mouseDrag(list, list.width / 2, list.height / 4, 0, list.height * 0.6, Qt.LeftButton,
            Qt.NoModifier, 20)
        tryVerify(() => !list.moving)

        compare(findById("d").shownMonth, 5)
        verify(shownMonthAligned())
    }

    function localTime(year, month, day, hour = 0, minute = 0)
    {
        return new Date(year, month - 1, day, hour, minute).getTime()
    }

    function dayRange(year, month, day)
    {
        return NxGlobals.timePeriodFromInterval(
            localTime(year, month, day), localTime(year, month, day + 1))
    }

    function hourRange(year, month, day, hour)
    {
        return NxGlobals.timePeriodFromInterval(
            localTime(year, month, day, hour), localTime(year, month, day, hour + 1))
    }

    function addDays(date, days)
    {
        const result = new Date(date)
        result.setDate(result.getDate() + days)
        return result
    }

    function showPosition(position)
    {
        control.position = position
        control.resetToCurrentPosition()
    }

    // The index of the month in the middle of the month list.
    function shownListIndex()
    {
        const list = findById("monthsList")
        return list.indexAt(list.contentX + list.width / 2, list.contentY + list.height / 2)
    }

    // Whether the shown month starts at the top of the month list.
    function shownMonthAligned()
    {
        const list = findById("monthsList")
        const item = list.itemAtIndex(findById("d").shownIndex)
        return !!item && Math.abs(item.y - list.contentY) < 0.5
    }

    function compareSelection(startTimeMs, endTimeMs)
    {
        const selection = findById("selection")
        compare(selection.startTimeMs, startTimeMs)
        compare(selection.endTimeMs, endTimeMs)
    }

    // The value of the quick interval with the given text, see QuickIntervals.qml.
    function quickInterval(text)
    {
        const intervals = Array.from(findById("quickIntervals").children)
        const repeater = intervals.find(item => item.model !== undefined)
        const entry = repeater.model.find(entry => entry.text === text)
        verify(entry, `No quick interval "${text}"`)
        return entry.interval
    }
}
