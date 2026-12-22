// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.LabeledSwitch"

    component: LabeledSwitch
    {
        width: 300
        text: "Switch"
    }
    spiedSignals: ["clicked"]

    property int handlerCallCount: 0

    function test_clicked()
    {
        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_clickToggles()
    {
        mouseClick(control)
        tryCompare(control, "checkState", Qt.Checked)

        mouseClick(control)
        tryCompare(control, "checkState", Qt.Unchecked)
    }

    function test_clickOnIndicatorToggles()
    {
        mouseClick(findById("indicator"))
        tryCompare(control, "checkState", Qt.Checked)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_notInteractive()
    {
        control.interactive = false

        mouseClick(control)
        mouseClick(findById("indicator"))
        tryCompare(signalSpy("clicked"), "count", 0)
        tryCompare(control, "checkState", Qt.Unchecked)
    }

    function test_manualStateChange()
    {
        control.manualStateChange = true

        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
        tryCompare(control, "checkState", Qt.Unchecked)
    }

    function test_hiddenIndicatorIsNotToggled()
    {
        control.showIndicator = false

        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
        tryCompare(control, "checkState", Qt.Unchecked)
    }

    function test_customAreaClickHandler()
    {
        handlerCallCount = 0
        control.customAreaClickHandler = () => { ++handlerCallCount }

        // A click outside the indicator goes to the handler only.
        mouseClick(control)
        tryCompare(testCase, "handlerCallCount", 1)
        tryCompare(signalSpy("clicked"), "count", 0)
        tryCompare(control, "checkState", Qt.Unchecked)

        // A click on the indicator still toggles the switch.
        mouseClick(findById("indicator"))
        tryCompare(control, "checkState", Qt.Checked)
        tryCompare(signalSpy("clicked"), "count", 1)
        tryCompare(testCase, "handlerCallCount", 1)
    }

    function test_extraText()
    {
        const content = control.contentItem
        const textItem = findById("textItem")
        const extraTextItem = findById("extraTextItem")
        const heightWithoutExtraText = content.implicitHeight
        compare(extraTextItem.visible, false)
        verify(textItem.lineHeight > textItem.font.pixelSize)

        // The content gets higher, and the line of the main text gets lower.
        control.extraText = "Extra text"
        compare(extraTextItem.visible, true)
        verify(content.implicitHeight > heightWithoutExtraText)
        compare(textItem.lineHeight, textItem.font.pixelSize)
    }

    function test_icon()
    {
        const image = findById("image")
        const centralArea = findById("centralArea")
        const textItem = findById("textItem")
        compare(image.visible, false)
        compare(centralArea.x, 0)

        control.icon = "image://skin/24x24/Outline/close.svg?primary=light10"
        tryCompare(image, "status", Image.Ready)
        compare(image.visible, true)

        // The text is to the right of the icon, which is centered at the line of the text.
        verify(centralArea.x > image.x + image.width)
        compare(image.y + image.height / 2, textItem.y + textItem.height / 2)
    }

    function test_customArea()
    {
        const holder = findById("customAreaHolder")
        compare(holder.visible, false)

        const area = createTemporaryObject(customAreaComponent, testCase)
        verify(!!area, "Component exists")
        control.customArea = area
        compare(area.parent, holder)
        compare(holder.visible, true)

        // The custom area is shown only together with the indicator.
        control.showIndicator = false
        compare(holder.visible, false)
    }

    function test_customAreaIsReset()
    {
        const holder = findById("customAreaHolder")
        const area = createTemporaryObject(customAreaComponent, testCase)
        verify(!!area, "Component exists")
        control.customArea = area
        compare(holder.visible, true)

        control.customArea = null
        compare(holder.visible, false)
    }

    function test_separatorIsShownWithCustomArea()
    {
        const separator = findById("separator")
        compare(separator.visible, false)

        const area = createTemporaryObject(customAreaComponent, testCase)
        verify(!!area, "Component exists")
        control.customArea = area
        compare(separator.visible, true)

        control.customArea = null
        compare(separator.visible, false)
    }

    Component
    {
        id: customAreaComponent

        Item
        {
            width: 24
            height: 24
        }
    }
}
