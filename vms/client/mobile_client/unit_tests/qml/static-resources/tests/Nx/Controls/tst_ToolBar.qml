// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.ToolBar"

    component: ToolBar
    {
        title: "Title"
        leftButtonIcon.source: "image://skin/24x24/Outline/close.svg?primary=light10"
    }
    spiedSignals: ["clicked", "leftButtonClicked"]

    readonly property string longTitle:
        "A title which is much longer than the tool bar and does not fit into it at all"

    /** The tool bar has no implicit width: it takes the width of its parent. */
    function test_implicitSize()
    {
        verify(control.implicitHeight > 0)
        verify(control.implicitHeight <= testCase.height)
        compare(control.width, testCase.width)
    }

    function test_widthFollowsParent()
    {
        control.parent = narrowParent
        compare(control.width, narrowParent.width)

        control.parent = null
        verify(control.width > 0)
    }

    function test_background()
    {
        const background = control.background
        compare(background.sourceComponent, findById("standardBackground"))

        control.useGradientBackground = true
        compare(background.sourceComponent, findById("gradientBackground"))
        tryCompare(background.item, "status", Image.Ready)
    }

    function test_leftButtonIsShownWithIcon()
    {
        compare(findById("leftButton").visible, true)

        const toolBar = createTemporaryObject(toolBarWithControls, testCase)
        verify(!!toolBar, "Component exists")
        compare(findById("leftButton", toolBar).visible, false)
    }

    function test_leftButtonFollowsIcon()
    {
        const leftButton = findById("leftButton")
        const iconSource = control.leftButtonIcon.source
        compare(leftButton.visible, true)

        control.leftButtonIcon.source = ""
        compare(leftButton.visible, false)

        control.leftButtonIcon.source = iconSource
        compare(leftButton.visible, true)
    }

    function test_leftButtonIsShownWithMissingIcon()
    {
        const leftButton = findById("leftButton")
        ignoreWarning(/Cannot open: qrc:\/\/\/images\/no_such_image\.png/)
        control.leftButtonIcon.source = "qrc:///images/no_such_image.png"
        compare(leftButton.visible, true)

        // The button has no icon to show, but it still can be clicked.
        mouseClick(leftButton)
        compare(signalSpy("leftButtonClicked").count, 1)
    }

    function test_leftButtonClicked()
    {
        mouseClick(findById("leftButton"))
        tryCompare(signalSpy("leftButtonClicked"), "count", 1)
        compare(signalSpy("clicked").count, 0)
    }

    function test_disabledLeftButtonIsNotClicked()
    {
        control.leftButtonEnabled = false

        // The click is neither for the button nor for the tool bar.
        mouseClick(findById("leftButton"))
        compare(signalSpy("leftButtonClicked").count, 0)
        compare(signalSpy("clicked").count, 0)
    }

    function test_clickedOnTitle()
    {
        // The title takes no clicks: it is a part of the tool bar.
        mouseClick(findById("label"))
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_notClickedOutsideCenter_data()
    {
        return [
            {tag: "left edge", left: true},
            {tag: "right edge", left: false}
        ]
    }

    /** Only the center area is the tool bar for a click: its edges belong to the controls. */
    function test_notClickedOutsideCenter(data)
    {
        const container = findById("centerControlContainer")
        const containerBegin = container.mapToItem(control, 0, 0).x
        const containerEnd = container.mapToItem(control, container.width, 0).x
        verify(containerBegin > 0)
        verify(containerEnd < control.width)

        // A point between the center area and the edge of the tool bar, outside the left button.
        const leftButton = findById("leftButton")
        const leftButtonEnd = leftButton.mapToItem(control, leftButton.width, 0).x
        verify(leftButtonEnd < containerBegin)
        const x = data.left
            ? (leftButtonEnd + containerBegin) / 2
            : (containerEnd + control.width) / 2

        mouseClick(control, x, control.height / 2)
        compare(signalSpy("clicked").count, 0)
        compare(signalSpy("leftButtonClicked").count, 0)
    }

    function test_shortTitleIsCentered()
    {
        const container = findById("centerControlContainer")
        const label = findById("label")
        compare(label.width, label.implicitWidth)
        compare(label.x + label.width / 2, container.width / 2)
    }

    function test_longTitleIsElided()
    {
        const label = findById("label")
        control.title = longTitle
        verify(label.implicitWidth > control.width)

        // The title starts at the edge of the center area and does not leave the tool bar.
        compare(label.x, 0)
        verify(label.width < label.implicitWidth)
        verify(label.mapToItem(control, label.width, 0).x <= control.width)
    }

    function test_longTitleLeavesPlaceForRightControl()
    {
        const toolBar = createTemporaryObject(toolBarWithControls, testCase)
        verify(!!toolBar, "Component exists")

        const container = findById("centerControlContainer", toolBar)
        const label = findById("label", toolBar)
        verify(label.implicitWidth > toolBar.width)
        compare(label.x, 0)
        compare(label.width, container.width)
    }

    function test_titleUnderline()
    {
        const underline = findById("labelUnderline")
        compare(underline.visible, true)

        control.title = ""
        compare(underline.visible, false)
    }

    function test_centerControl()
    {
        compare(findById("customCenterControlContainer").visible, false)

        const toolBar = createTemporaryObject(toolBarWithControls, testCase)
        verify(!!toolBar, "Component exists")
        compare(findById("customCenterControlContainer", toolBar).visible, true)
    }

    Component
    {
        id: toolBarWithControls

        ToolBar
        {
            title: testCase.longTitle

            centerControl: Item {}

            rightControl: Item
            {
                width: 24
                height: 24
            }
        }
    }

    Item
    {
        id: narrowParent

        width: 200
        height: 100
    }
}
