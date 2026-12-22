// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.Ripple"

    component: Ripple
    {
        fadeInDuration: 30
        fadeOutDuration: 30
    }

    /** The ripple has no implicit size: it is sized by `size`. */
    function test_implicitSize()
    {
        compare(control.implicitWidth, 0)
        compare(control.implicitHeight, 0)
    }

    function test_centerPosition()
    {
        control.size = 40
        control.centerX = 100
        control.centerY = 60
        compare(control.x + control.width / 2, 100)
        compare(control.y + control.height / 2, 60)
    }

    function test_scaleDuration()
    {
        control.fadeInDuration = 40
        control.fadeOutDuration = 60
        compare(control.scaleDuration, 100)
    }

    function test_fadeIn()
    {
        const circle = findById("circle")
        control.fadeIn(100, 60)
        compare(control.centerX, 100)
        compare(control.centerY, 60)

        // The ripple grows while it fades in.
        compare(findById("sizeAnimation").duration, control.fadeInDuration)
        tryCompare(circle, "opacity", 1)
        tryCompare(circle, "width", control.size)
    }

    function test_fadeInKeepsScaleDuration()
    {
        control.fadeIn()
        control.fadeInDuration = 40
        control.fadeOutDuration = 60
        compare(control.scaleDuration, 100)
    }

    function test_fadeInWithoutPosition()
    {
        control.centerX = 100
        control.centerY = 60
        control.fadeIn()
        compare(control.centerX, 100)
        compare(control.centerY, 60)
    }

    function test_fadeOut()
    {
        control.fadeIn()
        tryCompare(findById("circle"), "opacity", 1)

        // The ripple destroys itself when it has faded out.
        control.fadeOut()
        tryCompare(testCase, "control", null)
    }

    function test_splash()
    {
        control.splash(100, 60)
        compare(control.centerX, 100)
        compare(control.centerY, 60)

        // The ripple grows while it fades in and out.
        compare(findById("sizeAnimation").duration, control.scaleDuration)

        // The ripple fades in, fades out and destroys itself.
        tryCompare(testCase, "control", null)
    }

    function test_splashWithoutPosition()
    {
        control.centerX = 100
        control.centerY = 60
        control.splash()
        compare(control.centerX, 100)
        compare(control.centerY, 60)
    }
}
