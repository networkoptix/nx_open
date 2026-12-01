// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Items.ProxyItem"

    component: ProxyItem { width: 100; height: 100 }

    function test_implicitSize()
    {
        // No implicit size without a target: the proxy takes it from the target.
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_previousTargetIsDetached()
    {
        const first = createTarget()
        const second = createTarget()

        control.target = first
        compare(first.parent, control)

        control.target = second
        compare(second.parent, control)
        compare(first.parent, null)
    }

    function test_targetIsDetachedWhenReset()
    {
        const target = createTarget()

        control.target = target
        compare(target.parent, control)

        control.target = null
        compare(target.parent, null)
    }

    function test_backgroundIsKept()
    {
        const first = createTarget()
        const second = createTarget()

        control.target = first
        control.target = second
        compare(control.background.parent, control)

        control.target = null
        compare(control.background.parent, control)
    }

    function createTarget()
    {
        const result = createTemporaryObject(targetComponent, testCase)
        verify(!!result, "Component exists")
        return result
    }

    Component
    {
        id: targetComponent

        Item {}
    }
}
