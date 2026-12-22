// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.Button"

    component: Button { text: "Button" }
    spiedSignals: ["clicked", "pressAndHold", "canceled"]

    function test_clicked()
    {
        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_longPressClicks()
    {
        mousePress(control)
        tryCompare(signalSpy("pressAndHold"), "count", 1)

        mouseRelease(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_canceledLongPressDoesNotClick()
    {
        mousePress(control)
        tryCompare(signalSpy("pressAndHold"), "count", 1)

        mouseMove(control, -10, -10)
        mouseRelease(control, -10, -10)
        tryCompare(signalSpy("canceled"), "count", 1)
        tryCompare(signalSpy("clicked"), "count", 0)

        // The canceled long press is forgotten: the next click is a single one.
        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_pressedTextColor()
    {
        control.textColor = "#112233"
        control.pressedTextColor = "#445566"
        compare(control.contentItem.color, "#112233")

        mousePress(control)
        tryCompare(control.contentItem, "color", "#445566")

        mouseRelease(control)
        tryCompare(control.contentItem, "color", "#112233")
    }

    function test_backgroundColor_data()
    {
        return [
            {tag: "normal", flat: false, enabled: true, color: "#112233"},
            {tag: "disabled", flat: false, enabled: false, color: "#112233"},
            {tag: "flat", flat: true, enabled: true, color: "#00000000"},
            {tag: "flat, disabled", flat: true, enabled: false, color: "#00000000"}
        ]
    }

    function test_backgroundColor(data)
    {
        control.color = "#112233"
        control.flat = data.flat
        control.enabled = data.enabled
        compare(control.background.color, data.color)
    }

    function test_hoveredBackgroundColor()
    {
        control.hoverEnabled = true
        control.color = "#112233"
        control.hoveredColor = "#445566"

        mouseMove(control)
        tryCompare(control.background, "color", "#445566")

        mouseMove(control, -10, -10)
        tryCompare(control.background, "color", "#112233")
    }

    function test_hoveredColorIsLighterByDefault()
    {
        control.color = "#404040"
        verify(control.hoveredColor.hslLightness > control.color.hslLightness)
    }

    function test_disabledIsDimmed()
    {
        compare(control.background.opacity, 1)

        control.enabled = false
        compare(control.background.opacity, 0.3)
    }

    function test_labelPadding()
    {
        verify(control.labelPadding > 0)

        control.text = ""
        compare(control.labelPadding, 0)
    }

    function test_implicitWidth()
    {
        // Without a text the background defines the size.
        control.text = ""
        compare(control.implicitWidth,
            control.background.implicitWidth + control.leftPadding + control.rightPadding)

        control.text = "A text which is wider than the background"
        verify(control.contentItem.implicitWidth > control.background.implicitWidth)
        compare(control.implicitWidth,
            control.contentItem.implicitWidth + control.leftPadding + control.rightPadding)
    }
}
