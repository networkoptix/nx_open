// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.CircleBusyIndicator"

    component: CircleBusyIndicator {}

    function test_indeterminateByDefault()
    {
        verify(control.progress < 0)
        compare(findById("rotationAnimation").running, true)
        compare(findById("arcAnimation").running, true)
    }

    function test_progressStopsAnimation()
    {
        const rotationAnimation = findById("rotationAnimation")
        const arcAnimation = findById("arcAnimation")

        control.progress = 30
        compare(rotationAnimation.running, false)
        compare(arcAnimation.running, false)

        control.progress = -1
        compare(rotationAnimation.running, true)
        compare(arcAnimation.running, true)
    }

    function test_hiddenIsNotAnimated()
    {
        const rotationAnimation = findById("rotationAnimation")
        const arcAnimation = findById("arcAnimation")

        control.visible = false
        compare(rotationAnimation.running, false)
        compare(arcAnimation.running, false)

        control.visible = true
        compare(rotationAnimation.running, true)
        compare(arcAnimation.running, true)
    }

    function test_notRunning()
    {
        const rotationAnimation = findById("rotationAnimation")
        const arcAnimation = findById("arcAnimation")

        control.running = false
        compare(rotationAnimation.running, false)
        compare(arcAnimation.running, false)
        compare(control.contentItem.visible, false)

        // Showing the indicator does not start it.
        control.visible = false
        control.visible = true
        compare(rotationAnimation.running, false)
        compare(arcAnimation.running, false)

        control.running = true
        compare(rotationAnimation.running, true)
        compare(arcAnimation.running, true)
        compare(control.contentItem.visible, true)
    }

    function test_progress_data()
    {
        return [
            {tag: "empty", progress: 0, arcEnd: 0},
            {tag: "half", progress: 50, arcEnd: Math.PI},
            {tag: "full", progress: 100, arcEnd: 2 * Math.PI},
            {tag: "above the maximum", progress: 150, arcEnd: 2 * Math.PI}
        ]
    }

    function test_progress(data)
    {
        const canvas = findById("canvas")

        // The indeterminate animation has turned the arc.
        tryVerify(() => canvas.rotation > -90)

        control.progress = data.progress
        tryCompare(canvas, "arcStart", 0)
        tryCompare(canvas, "arcEnd", data.arcEnd)

        // The arc of the progress starts at the top.
        compare(canvas.rotation, -90)
    }

    function test_showingKeepsProgress()
    {
        const canvas = findById("canvas")
        control.progress = 50
        tryCompare(canvas, "arcEnd", Math.PI)

        control.visible = false
        control.visible = true
        compare(canvas.arcEnd, Math.PI)
        compare(findById("arcAnimation").running, false)
    }
}
