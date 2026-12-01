// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Items.HorizontalSlide"

    component: HorizontalSlide { width: 100; height: 50; duration: 100 }

    // State of the control at the moment it asks to update the content.
    property var stateAtUpdate: null

    function init()
    {
        initBase()
        stateAtUpdate = null
    }

    function test_implicitSize()
    {
        // No implicit size: the item is sized by its parent.
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_slide_data()
    {
        return [
            {tag: "left", direction: -1},
            {tag: "right", direction: 1},
        ]
    }

    function test_slide(data)
    {
        const d = findById("d")
        const image = findById("image")
        const update = () => { stateAtUpdate = {offset: d.xOffset, imageVisible: image.visible} }

        if (data.direction < 0)
            control.slideLeft(update)
        else
            control.slideRight(update)

        // The content is updated when its old state is captured and the animation has started.
        tryVerify(() => stateAtUpdate !== null)
        compare(stateAtUpdate.offset, -data.direction * control.width)
        compare(stateAtUpdate.imageVisible, true)

        tryCompare(image, "visible", false)
        compare(d.xOffset, 0)
    }
}
