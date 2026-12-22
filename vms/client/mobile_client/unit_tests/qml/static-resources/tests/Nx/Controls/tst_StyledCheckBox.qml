// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Core
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.StyledCheckBox"

    component: StyledCheckBox
    {
        width: 300
        text: "Title"
    }

    function test_clickToggles()
    {
        mouseClick(control)
        tryCompare(control, "checked", true)

        mouseClick(control)
        tryCompare(control, "checked", false)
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

    function test_titleColor()
    {
        const title = findById("title")
        verify(Qt.colorEqual(title.color, ColorTheme.colors.light10))

        control.checked = true
        verify(Qt.colorEqual(title.color, ColorTheme.colors.brand_core))
    }

    function test_checkMark()
    {
        const checkMark = findById("checkMarkItem", control.indicator)
        compare(checkMark.opacity, 0)

        control.checked = true
        compare(checkMark.opacity, 1)
    }

    function test_description()
    {
        const description = findById("description")
        verify(waitForPolish(Window.window))

        const heightWithoutDescription = control.implicitHeight
        compare(description.visible, false)

        control.description = "Description"
        compare(description.visible, true)
        verify(waitForPolish(Window.window))
        verify(control.implicitHeight > heightWithoutDescription)
    }

    function test_icon()
    {
        const icon = findById("icon")
        compare(icon.visible, false)

        control.iconSource = "image://skin/24x24/Outline/close.svg?primary=light10"
        tryCompare(icon, "status", Image.Ready)
        compare(icon.visible, true)
    }
}
