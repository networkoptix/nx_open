// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.SearchEdit"

    component: SearchEdit
    {
        width: 200
        height: 36
    }
    spiedSignals: ["accepted"]

    function test_accepted()
    {
        const textField = findById("textField")
        textField.forceActiveFocus()
        verify(textField.activeFocus)
        control.text = "query"

        keyClick(Qt.Key_Return)
        tryCompare(signalSpy("accepted"), "count", 1)
    }

    function test_acceptingDropsFocus()
    {
        const textField = findById("textField")
        textField.forceActiveFocus()
        verify(textField.activeFocus)

        keyClick(Qt.Key_Return)
        tryCompare(textField, "activeFocus", false)
    }

    function test_activeFocusGoesToField()
    {
        const textField = findById("textField")
        compare(textField.activeFocus, false)

        control.forceActiveFocus()
        compare(textField.activeFocus, true)
    }

    function test_resetFocus()
    {
        const textField = findById("textField")
        textField.forceActiveFocus()
        verify(textField.activeFocus)

        control.resetFocus()
        compare(textField.activeFocus, false)
    }

    function test_clear()
    {
        control.text = "query"
        control.clear()
        compare(control.text, "")
    }

    function test_clearButtonIsShownWithText()
    {
        const textField = findById("textField")
        const clearButton = findById("clearButton")
        const paddingWithoutButton = textField.rightPadding
        compare(clearButton.visible, false)

        textField.focus = true
        control.text = "query"
        tryCompare(clearButton, "visible", true)
        verify(textField.rightPadding > paddingWithoutButton)

        control.text = ""
        tryCompare(clearButton, "visible", false)
        compare(textField.rightPadding, paddingWithoutButton)
    }

    function test_clearButtonIsHiddenWithoutHasClearButton()
    {
        const clearButton = findById("clearButton")
        findById("textField").focus = true
        control.text = "query"
        tryCompare(clearButton, "visible", true)

        control.hasClearButton = false
        tryCompare(clearButton, "visible", false)
    }

    function test_clearButtonClearsText()
    {
        const clearButton = findById("clearButton")
        findById("textField").focus = true
        control.text = "query"
        tryCompare(clearButton, "opacity", 1)

        mouseClick(clearButton)
        tryCompare(control, "text", "")
    }
}
