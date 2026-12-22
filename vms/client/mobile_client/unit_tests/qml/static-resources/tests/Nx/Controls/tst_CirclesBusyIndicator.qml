// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.CirclesBusyIndicator"

    component: CirclesBusyIndicator {}

    function test_circlesGrowWithIndex()
    {
        const repeater = findById("repeater")
        verify(repeater.count > 0)

        let previousWidth = 0
        for (let i = 0; i < repeater.count; ++i)
        {
            const circle = repeater.itemAt(i)
            verify(!!circle, "Object exists")
            verify(circle.width > previousWidth)
            compare(circle.height, circle.width)
            previousWidth = circle.width
        }

        // The largest circle fits the indicator.
        verify(previousWidth <= control.implicitWidth)
    }

    function test_animationFollowsRunning()
    {
        const repeater = findById("repeater")
        verify(repeater.count > 0)

        const animations = []
        for (let i = 0; i < repeater.count; ++i)
            animations.push(findById("animation", repeater.itemAt(i)))

        for (const animation of animations)
            compare(animation.running, true)

        control.running = false
        for (const animation of animations)
            compare(animation.running, false)

        control.running = true
        for (const animation of animations)
            compare(animation.running, true)
    }
}
