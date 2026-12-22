// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.SnackBar"

    component: SnackBar { text: "Message" }
    spiedSignals: ["clicked"]

    function openControl()
    {
        control.open()
        tryCompare(control, "opened", true)

        // The content is laid out on polish, after open() has returned.
        verify(waitForPolish(Window.window))
    }

    function test_gaps()
    {
        openControl()

        // The gap at the right is the same as the one at the left.
        verify(control.x > 0)
        compare(testCase.width - (control.x + control.width), control.x)
    }

    function test_timerRunsWhileVisible()
    {
        const closeTimer = findById("closeTimer")
        compare(closeTimer.running, false)

        openControl()
        compare(closeTimer.running, true)

        control.close()
        tryCompare(control, "visible", false)
        compare(closeTimer.running, false)
    }

    function test_closesByTimer()
    {
        // Do not wait for the whole time of the message.
        findById("closeTimer").interval = 50

        control.open()
        tryCompare(control, "opened", true)
        tryCompare(control, "visible", false)
    }

    function test_actionButtonIsShownWithText()
    {
        const actionButton = findById("actionButton")
        openControl()
        compare(actionButton.visible, false)

        control.buttonText = "Undo"
        compare(actionButton.visible, true)
    }

    function test_clicked()
    {
        control.buttonText = "Undo"
        openControl()

        mouseClick(findById("actionButton"))
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_closeButtonCloses()
    {
        openControl()

        mouseClick(findById("closeButton"))
        tryCompare(control, "visible", false)
    }

    function test_longMessageWithLongButtonUsesOneColumn()
    {
        const grid = findById("grid")
        control.buttonText = "A long text of the button"
        openControl()
        compare(grid.columns, 2)

        const heightWithTwoColumns = control.height
        control.text = "A long message which does not fit into one line of the bar"
        tryCompare(grid, "columns", 1)
        verify(waitForPolish(Window.window))
        verify(control.height > heightWithTwoColumns)
    }

    function test_longMessageWithShortButtonUsesTwoColumns()
    {
        const grid = findById("grid")
        openControl()

        control.text = "A long message which does not fit into one line of the bar"
        verify(waitForPolish(Window.window))
        compare(grid.columns, 2)
    }
}
