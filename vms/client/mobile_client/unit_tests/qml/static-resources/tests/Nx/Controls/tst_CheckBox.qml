// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.CheckBox"

    component: CheckBox { text: "Check box" }

    function test_clickToggles()
    {
        mouseClick(control)
        tryCompare(control, "checked", true)

        mouseClick(control)
        tryCompare(control, "checked", false)
    }

    function test_labelFitsImplicitWidth()
    {
        compare(control.width, control.implicitWidth)
        compare(control.contentItem.truncated, false)
    }

    function test_labelIsHiddenWithoutText()
    {
        compare(control.contentItem.visible, true)

        control.text = ""
        compare(control.contentItem.visible, false)
    }

    function test_indicatorFollowsChecked()
    {
        const indicator = control.indicator
        const box = findById("backgroundRect", indicator)
        const checkMark = findById("checkMarkItem", indicator)
        indicator.color = "#112233"
        indicator.backgroundColor = "#445566"
        indicator.checkedColor = "#778899"

        compare(box.color, "#445566")
        compare(box.border.color, "#112233")
        compare(checkMark.opacity, 0)

        // The check box keeps the border of the checked indicator.
        control.checked = true
        compare(box.color, "#778899")
        compare(box.border.color, "#112233")
        compare(checkMark.opacity, 1)
    }
}
