// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Items.Breadcrumb"

    component: Breadcrumb { width: 300 }
    spiedSignals: ["itemClicked"]

    function test_implicitSize()
    {
        // No implicit size: the panel has a fixed height and takes the width of its parent.
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_itemClicked()
    {
        control.model = createPath(2)
        verify(waitForPolish(Window.window))

        const item = findById("breadcrumbList").itemAtIndex(1)
        verify(!!item, "Object exists")

        mouseClick(findById("breadcrumbButtonBackground", item))
        tryCompare(signalSpy("itemClicked"), "count", 1)
        compare(signalSpy("itemClicked").signalArguments[0][0], "node1")
    }

    function test_onlyLastItemHasNoArrowSpace()
    {
        control.model = createPath(2)
        verify(waitForPolish(Window.window))

        const list = findById("breadcrumbList")
        const first = list.itemAtIndex(0)
        verify(!!first, "Object exists")
        const last = list.itemAtIndex(1)
        verify(!!last, "Object exists")

        compare(first.lastItem, false)
        verify(first.width > findById("breadcrumbButtonBackground", first).width)

        compare(last.lastItem, true)
        compare(last.width, findById("breadcrumbButtonBackground", last).width)
    }

    function test_fadesAreHiddenWhenPathFits()
    {
        control.model = createPath(2)

        tryCompare(findById("fadeTimer"), "running", false)
        tryCompare(findById("leftFade"), "opacity", 0)
        tryCompare(findById("rightFade"), "opacity", 0)
    }

    function test_longPathIsShownFromItsEnd()
    {
        const list = findById("breadcrumbList")
        const leftFade = findById("leftFade")
        const rightFade = findById("rightFade")

        control.model = createPath(10)

        tryCompare(findById("fadeTimer"), "running", false)
        compare(list.atXEnd, true)
        tryCompare(leftFade, "opacity", 1)
        tryCompare(rightFade, "opacity", 0)

        list.positionViewAtBeginning()
        tryCompare(leftFade, "opacity", 0)
        tryCompare(rightFade, "opacity", 1)
    }

    function createPath(length)
    {
        const result = []
        for (let i = 0; i < length; ++i)
            result.push({name: `Folder ${i}`, nodeId: `node${i}`})

        return result
    }
}
