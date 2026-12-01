// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Items.DummyMessage"

    component: DummyMessage { width: 300; height: 300 }
    spiedSignals: ["buttonClicked"]

    function test_implicitSize()
    {
        // No implicit width: the texts take the width of the message.
        control.title = "Title"
        verify(waitForPolish(Window.window))
        verify(control.implicitHeight > 0)
        verify(control.implicitHeight <= testCase.height)
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_emptyTextIsHidden_data()
    {
        return [
            {tag: "title", property: "title", itemId: "title"},
            {tag: "description", property: "description", itemId: "description"},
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

    function test_imageIsHiddenInCompactMode()
    {
        const image = findById("image")
        compare(image.visible, false)

        control.image = "image://skin/64x64/Outline/notfound.svg?primary=light10"
        tryCompare(image, "status", Image.Ready)
        compare(image.visible, true)

        control.compact = true
        compare(image.visible, false)
    }

    function test_contentIsCenteredOnDemand()
    {
        const contentColumn = findById("contentColumn")
        control.title = "Title"
        verify(waitForPolish(Window.window))

        control.centered = true
        compare(contentColumn.y + contentColumn.height / 2, contentColumn.parent.height / 2)

        const centeredY = contentColumn.y
        control.centered = false
        verify(contentColumn.y < centeredY)
    }
}
