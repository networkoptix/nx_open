// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    name: "Nx.Items.Placeholder"

    component: Placeholder { width: 300; height: 300; text: "Nothing Found" }
    spiedSignals: ["buttonClicked"]

    function test_emptyTextIsHidden_data()
    {
        return [
            {tag: "description", property: "description", itemId: "placeholderDescription"},
            {tag: "button", property: "buttonText", itemId: "button"},
        ]
    }

    function test_emptyTextIsHidden(data)
    {
        const item = findById(data.itemId)
        compare(item.visible, false)

        control[data.property] = "Text"
        compare(item.visible, true)

        control[data.property] = ""
        compare(item.visible, false)
    }

    function test_buttonClicked()
    {
        control.buttonText = "Retry"
        verify(waitForPolish(Window.window))

        mouseClick(findById("button"))
        tryCompare(signalSpy("buttonClicked"), "count", 1)
    }

    function test_implicitWidthIsLimited()
    {
        control.maximumWidth = 1000
        verify(control.implicitWidth < control.maximumWidth)

        control.maximumWidth = 50
        compare(control.implicitWidth, 50)
    }

    function test_contentWidth_data()
    {
        return [
            {tag: "narrow item", width: 150, maximumWidth: 200, contentWidth: 130},
            {tag: "wide item", width: 300, maximumWidth: 200, contentWidth: 180},
        ]
    }

    function test_contentWidth(data)
    {
        control.horizontalPadding = 10
        control.maximumWidth = data.maximumWidth
        control.width = data.width
        compare(findById("layout").width, data.contentWidth)
    }
}
