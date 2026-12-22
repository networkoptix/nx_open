// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.Page"

    component: Page
    {
        width: 300
        height: 300
        title: "Title"
    }

    property int backHandlerCallCount: 0
    property var backHandlerArgument: null

    function cleanup()
    {
        stackView.clear()
    }

    /** Makes the page the second one in the stack. */
    function pushAsSecondPage()
    {
        stackView.push(itemComponent, StackView.Immediate)
        stackView.push(control, StackView.Immediate)
    }

    /** Pushes the page and makes the stack view create one more page above it. */
    function pushSecondPage()
    {
        stackView.push(control, StackView.Immediate)

        const page = stackView.push(component, StackView.Immediate)
        verify(!!page, "Component exists")
        return page
    }

    function test_pageStatus()
    {
        compare(control.activePage, false)

        stackView.push(control, StackView.Immediate)
        compare(control.activePage, true)
        compare(control.pageStatus, StackView.Active)

        stackView.push(itemComponent, StackView.Immediate)
        compare(control.activePage, false)
        compare(control.pageStatus, StackView.Inactive)
    }

    function test_backButtonIsShownOnSecondPage()
    {
        const secondPage = pushSecondPage()
        compare(findById("leftButton", secondPage.toolBar).visible, true)

        stackView.pop(StackView.Immediate)
        compare(findById("leftButton", control.toolBar).visible, false)
    }

    function test_leftButtonClicked()
    {
        const secondPage = pushSecondPage()
        leftButtonClickedSpy.target = secondPage
        leftButtonClickedSpy.clear()

        mouseClick(findById("leftButton", secondPage.toolBar))
        tryCompare(leftButtonClickedSpy, "count", 1)
    }

    function test_headerLine()
    {
        const headerLine = findById("headerLine")
        const toolBar = control.toolBar
        const warningPanel = control.warningPanel
        compare(headerLine.visible, true)
        compare(headerLine.width, toolBar.width)

        // Neither the tool bar nor the warning is shown.
        toolBar.visible = false
        compare(headerLine.visible, false)

        control.warningVisible = true
        compare(headerLine.visible, true)
        compare(headerLine.width, warningPanel.width)
    }

    function test_customBackHandler_data()
    {
        return [
            {tag: "escape", key: Qt.Key_Escape, isEscape: true},
            {tag: "back", key: Qt.Key_Back, isEscape: false}
        ]
    }

    function test_customBackHandler(data)
    {
        backHandlerCallCount = 0
        backHandlerArgument = null
        control.customBackHandler =
            (isEscKeyPressed) =>
            {
                ++backHandlerCallCount
                backHandlerArgument = isEscKeyPressed
            }
        pushAsSecondPage()
        control.forceActiveFocus()
        verify(control.activeFocus)

        // The handler replaces the return to the previous page.
        keyClick(data.key)
        tryCompare(testCase, "backHandlerCallCount", 1)
        compare(backHandlerArgument, data.isEscape)
        compare(stackView.depth, 2)
    }

    function test_backKeyReturnsToPreviousPage()
    {
        pushAsSecondPage()
        control.forceActiveFocus()
        verify(control.activeFocus)

        keyClick(Qt.Key_Escape)
        tryCompare(stackView, "depth", 1)
    }

    function test_backKeyOnFirstPage_data()
    {
        return [
            {tag: "back", key: Qt.Key_Back, handlerCallCount: 1},
            {tag: "escape", key: Qt.Key_Escape, handlerCallCount: 0}
        ]
    }

    function test_backKeyOnFirstPage(data)
    {
        backHandlerSpy.target = mainWindow
        backHandlerSpy.clear()
        stackView.push(control, StackView.Immediate)
        control.forceActiveFocus()
        verify(control.activeFocus)

        // There is no page to return to: the main window handles the key, unless it is Escape.
        keyClick(data.key)
        tryCompare(backHandlerSpy, "count", data.handlerCallCount)
        compare(stackView.depth, 1)
    }

    Component
    {
        id: itemComponent

        Item {}
    }

    StackView
    {
        id: stackView

        width: 300
        height: 300
    }

    SignalSpy
    {
        id: leftButtonClickedSpy

        signalName: "leftButtonClicked"
    }

    SignalSpy
    {
        id: backHandlerSpy

        signalName: "backHandlerCalled"
    }
}
