// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.Menu"

    component: Menu
    {
        MenuItem { text: "One" }
        MenuItem { text: "Two" }
    }

    /** The menu has no implicit width: its width is set by its items. */
    function test_implicitSize()
    {
        verify(control.implicitHeight > 0)
        verify(control.implicitHeight <= testCase.height)
        verify(control.width > 0)
        verify(control.width <= testCase.width)
    }

    function test_widthIsAtLeastMinimum()
    {
        compare(control.width, control.minimumWidth)

        control.minimumWidth = 300
        compare(control.width, 300)
    }

    function test_widthFitsWidestItem()
    {
        const wideItem = control.itemAt(1)
        verify(!!wideItem, "Object exists")

        wideItem.text = "An item which is wider than the minimum width"
        verify(wideItem.implicitWidth > control.minimumWidth)
        compare(control.width,
            wideItem.implicitWidth + control.leftPadding + control.rightPadding)
    }

    function test_itemToFocusAfterClose()
    {
        control.open()
        tryCompare(control, "opened", true)
        control.itemToFocusAfterClose = focusTarget

        control.close()
        tryCompare(focusTarget, "activeFocus", true)
        compare(control.itemToFocusAfterClose, null)
    }

    Item
    {
        id: focusTarget

        width: 10
        height: 10
    }
}
