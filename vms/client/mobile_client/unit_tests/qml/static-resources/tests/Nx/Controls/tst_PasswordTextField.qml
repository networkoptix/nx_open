// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.PasswordTextField"

    component: PasswordTextField { width: 300 }

    property int handlerCallCount: 0

    function test_forceActiveFocus()
    {
        const passwordField = findById("passwordField")
        compare(passwordField.activeFocus, false)

        control.forceActiveFocus()
        compare(passwordField.activeFocus, true)
    }

    function test_errorAfterFocusLoss_data()
    {
        return [
            {tag: "empty", password: "", hasError: true},
            {tag: "spaces", password: "   ", hasError: true},
            {tag: "letters", password: "secret", hasError: false},
            {tag: "numbers", password: "12345", hasError: false},
            {tag: "special characters", password: "p@ss w0rd!", hasError: false}
        ]
    }

    function test_errorAfterFocusLoss(data)
    {
        const passwordField = findById("passwordField")
        const errorPanel = findById("passwordErrorPanel")
        control.forceActiveFocus()
        verify(passwordField.activeFocus)
        control.password = data.password

        passwordField.focus = false
        compare(control.hasError, data.hasError)
        compare(errorPanel.opened, data.hasError)
        compare(errorPanel.text, data.hasError ? "Password field cannot be empty" : "")
    }

    function test_focusClearsError()
    {
        const passwordField = findById("passwordField")
        control.forceActiveFocus()
        passwordField.focus = false
        compare(control.hasError, true)

        control.forceActiveFocus()
        compare(control.hasError, false)
        compare(findById("passwordErrorPanel").text, "")
    }

    function test_disablingDoesNotShowError()
    {
        const passwordField = findById("passwordField")
        control.forceActiveFocus()
        verify(passwordField.activeFocus)

        control.enabled = false
        compare(passwordField.activeFocus, false)
        compare(control.hasError, false)
    }

    function test_clearButtonIsShownWithPassword()
    {
        const passwordField = findById("passwordField")
        const clearButton = findById("clearPasswordButton")
        compare(clearButton.visible, false)
        compare(passwordField.rightPadding, 0)

        passwordField.focus = true
        control.password = "secret"
        tryCompare(clearButton, "visible", true)
        compare(passwordField.rightPadding, clearButton.width)

        control.password = ""
        tryCompare(clearButton, "visible", false)
        compare(passwordField.rightPadding, 0)
    }

    function test_clearButtonClearsPassword()
    {
        const clearButton = findById("clearPasswordButton")
        findById("passwordField").focus = true
        control.password = "secret"
        tryCompare(clearButton, "opacity", 1)

        mouseClick(clearButton)
        tryCompare(control, "password", "")
    }

    function test_clearPasswordHandler()
    {
        const clearButton = findById("clearPasswordButton")
        handlerCallCount = 0
        control.clearPasswordHandler = () => { ++handlerCallCount }
        findById("passwordField").focus = true
        control.password = "secret"
        tryCompare(clearButton, "opacity", 1)

        mouseClick(clearButton)
        tryCompare(testCase, "handlerCallCount", 1)
    }
}
