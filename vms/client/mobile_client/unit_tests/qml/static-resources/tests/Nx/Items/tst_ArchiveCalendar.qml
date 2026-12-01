// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    name: "Nx.Items.ArchiveCalendar"

    component: ArchiveCalendar { horizontal: true }
    spiedSignals: ["picked", "closeClicked"]

    // The horizontal calendar is wider than the default test window.
    width: 600

    function test_monthsAroundPosition_data()
    {
        return [
            {tag: "middle of the year", position: Date.UTC(2024, 5, 15, 12),
                months: [[2024, 5], [2024, 6], [2024, 7]]},
            {tag: "January", position: Date.UTC(2024, 0, 15, 12),
                months: [[2023, 12], [2024, 1], [2024, 2]]},
            {tag: "December", position: Date.UTC(2024, 11, 15, 12),
                months: [[2024, 11], [2024, 12], [2025, 1]]},
        ]
    }

    function test_monthsAroundPosition(data)
    {
        control.position = data.position
        control.resetToCurrentPosition()
        compareMonths(data.months)
    }

    function test_monthsInVerticalLayout()
    {
        control.horizontal = false
        control.position = Date.UTC(2024, 5, 15, 12)
        control.resetToCurrentPosition()
        compareMonths([[2024, 5], [2024, 6], [2024, 7]])
    }

    function test_nextMonth()
    {
        control.position = Date.UTC(2024, 11, 15, 12)
        control.resetToCurrentPosition()

        findById("loader").item.nextMonthClicked()
        tryVerify(() => findById("monthsModel").get(1).month === 1)
        compareMonths([[2024, 12], [2025, 1], [2025, 2]])
    }

    function test_previousMonth()
    {
        control.position = Date.UTC(2024, 0, 15, 12)
        control.resetToCurrentPosition()

        findById("loader").item.previousMonthClicked()
        tryVerify(() => findById("monthsModel").get(1).month === 12)
        compareMonths([[2023, 11], [2023, 12], [2024, 1]])
    }

    function test_dayPicked()
    {
        const position = Date.UTC(2020, 5, 15, 12)
        control.position = position
        control.resetToCurrentPosition()
        verify(waitForPolish(Window.window))

        const month = findById("loader").item.monthsList.itemAtIndex(1)
        verify(!!month, "Object exists")

        const days = findById("repeater", month)
        let currentDay = null
        for (let i = 0; i < days.count; ++i)
        {
            if (days.itemAt(i).current)
                currentDay = days.itemAt(i)
        }
        verify(!!currentDay, "Object exists")

        mouseClick(currentDay)
        tryCompare(signalSpy("picked"), "count", 1)

        // The start of the picked day.
        const picked = signalSpy("picked").signalArguments[0][0]
        const dayMs = 24 * 60 * 60 * 1000
        verify(picked <= position)
        verify(position - picked < dayMs)
    }

    function test_closeClicked()
    {
        findById("loader").item.closeClicked()
        compare(signalSpy("closeClicked").count, 1)
    }

    function compareMonths(months)
    {
        const monthsModel = findById("monthsModel")
        compare(monthsModel.count, months.length)

        for (let i = 0; i < months.length; ++i)
        {
            compare(monthsModel.get(i).year, months[i][0])
            compare(monthsModel.get(i).month, months[i][1])
        }
    }
}
