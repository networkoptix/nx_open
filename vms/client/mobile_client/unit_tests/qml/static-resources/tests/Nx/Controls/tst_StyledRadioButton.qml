// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.StyledRadioButton"

    component: StyledRadioButton
    {
        width: 300
        text: "Option"
    }

    function test_clickChecks()
    {
        mouseClick(control)
        tryCompare(control, "checked", true)
    }

    function test_disabledIsDimmed()
    {
        compare(control.opacity, 1)

        control.enabled = false
        compare(control.opacity, 0.3)
    }

    function test_backgroundColor()
    {
        control.backgroundColor = "#112233"
        control.checkedBackgroundColor = "#445566"
        compare(control.background.color, "#112233")

        control.checked = true
        compare(control.background.color, "#445566")
    }

    function test_textColor()
    {
        const textItem = findById("textItem")
        const extraTextItem = findById("extraTextItem")
        control.textColor = "#112233"
        control.checkedTextColor = "#445566"
        compare(textItem.color, "#112233")
        verify(!Qt.colorEqual(extraTextItem.color, control.checkedTextColor))

        control.checked = true
        compare(textItem.color, "#445566")
        compare(extraTextItem.color, "#445566")
    }

    function test_extraText()
    {
        const extraTextItem = findById("extraTextItem")
        compare(extraTextItem.visible, false)

        control.extraText = "Extra text"
        compare(extraTextItem.visible, true)
    }

    function test_iconSetsMinimumHeight()
    {
        const icon = findById("icon")
        const heightWithoutIcon = control.implicitHeight
        compare(icon.visible, false)

        control.icon.source = "image://skin/24x24/Outline/close.svg?primary=light10"
        tryCompare(icon, "status", Image.Ready)
        compare(icon.visible, true)
        verify(control.implicitHeight > heightWithoutIcon)
    }

    function test_textDoesNotOverlapIndicator()
    {
        const textArea = findById("textArea")
        verify(waitForPolish(Window.window))
        verify(textArea.mapToItem(control, textArea.width, 0).x <= control.indicator.x)
    }

    function test_textTakesPlaceOfMissingIndicator()
    {
        const button = createTemporaryObject(noIndicatorComponent, testCase)
        verify(!!button, "Component exists")
        verify(waitForPolish(Window.window))
        verify(findById("textArea", button).width > findById("textArea").width)
    }

    function test_checkedIndicatorHasNoBorder()
    {
        const indicator = control.indicator
        const box = findById("backgroundRect", indicator)
        indicator.color = "#112233"
        indicator.checkedColor = "#445566"
        compare(box.border.color, "#112233")

        // The border takes the color of the checked indicator.
        control.checked = true
        compare(box.border.color, "#445566")
        compare(box.color, "#445566")
    }

    Component
    {
        id: noIndicatorComponent

        StyledRadioButton
        {
            width: 300
            text: "Option"
            indicator: null
        }
    }
}
