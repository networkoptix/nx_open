// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.MenuButtonItem"

    component: MenuButtonItem { text: "Item" }
    spiedSignals: ["clicked"]

    function test_clicked()
    {
        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_implicitWidthFollowsParent()
    {
        compare(control.implicitWidth, testCase.width)

        control.parent = narrowParent
        compare(control.implicitWidth, narrowParent.width)

        control.parent = null
        compare(control.implicitWidth, 0)
    }

    function test_contentMargins()
    {
        const content = control.contentItem
        const mainArea = findById("mainArea")

        // The main area has equal margins at the left and the right, at the top and the bottom.
        compare(content.width - (mainArea.x + mainArea.width), mainArea.x)
        compare(content.implicitHeight - (mainArea.y + mainArea.height), mainArea.y)
    }

    function test_customArea()
    {
        const content = control.contentItem
        const mainArea = findById("mainArea")
        const customArea = findById("customArea")

        control.customAreaComponent = customAreaComponent
        verify(customArea.height > 0)

        // The custom area is below the main area. The margin below it is the same as the one
        // above the main area.
        verify(customArea.y > mainArea.y + mainArea.height)
        compare(content.implicitHeight - (customArea.y + customArea.height), mainArea.y)
    }

    function test_textWithoutIcon()
    {
        const mainArea = findById("mainArea")
        const textItem = findById("textItem")
        compare(textItem.x, 0)
        compare(textItem.width, mainArea.width)

        // The custom area starts where the text does.
        compare(findById("customArea").x, mainArea.x)
    }

    function test_textWithIcon()
    {
        const mainArea = findById("mainArea")
        const coloredIcon = findById("coloredIcon")
        const textItem = findById("textItem")

        control.icon.source = "image://skin/24x24/Outline/close.svg"
        tryCompare(coloredIcon, "status", Image.Ready)

        // The text is to the right of the icon and ends at the edge of the main area.
        verify(coloredIcon.width > 0)
        verify(textItem.x > coloredIcon.x + coloredIcon.width)
        compare(textItem.x + textItem.width, mainArea.width)

        // The custom area starts where the text does.
        compare(findById("customArea").x, mainArea.x + textItem.x)
    }

    Item
    {
        id: narrowParent

        width: 200
        height: 100
    }

    Component
    {
        id: customAreaComponent

        Item
        {
            implicitHeight: 30
        }
    }
}
