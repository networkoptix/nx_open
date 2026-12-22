// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.MaterialEffect"

    component: MaterialEffect
    {
        width: 120
        height: 80
        mouseArea: pressArea
    }

    /** The number of the ripples which the effect has now, the fading ones included. */
    function rippleCount()
    {
        let result = 0
        for (let i = 0; i < control.children.length; ++i)
        {
            if (control.children[i] instanceof Ripple)
                ++result
        }

        return result
    }

    /** The effect has no implicit size: it fills the item that it decorates. */
    function test_implicitSize()
    {
        compare(control.implicitWidth, 0)
        compare(control.implicitHeight, 0)
    }

    function test_radius()
    {
        compare(control.radius, 0)
        compare(control.layer.enabled, false)

        control.rounded = true
        compare(control.radius, control.width / 2)
        compare(control.layer.enabled, true)
    }

    function test_highlightFollowsPress()
    {
        const highlight = findById("highlightRectangle")
        compare(highlight.opacity, 0)

        mousePress(pressArea)
        tryCompare(highlight, "opacity", 1)

        mouseRelease(pressArea)
        tryCompare(highlight, "opacity", 0)
    }

    function test_highlightFollowsTapHandler()
    {
        const highlight = findById("highlightRectangle")
        control.mouseArea = tapHandler

        mousePress(tapItem)
        tryCompare(highlight, "opacity", 1)

        mouseRelease(tapItem)
        tryCompare(highlight, "opacity", 0)
    }

    function test_mouseAreaSetAfterCreation()
    {
        const effect = createTemporaryObject(effectWithoutMouseArea, testCase)
        verify(!!effect, "Component exists")

        const highlight = findById("highlightRectangle", effect)
        effect.mouseArea = pressArea

        mousePress(pressArea)
        tryCompare(highlight, "opacity", 1)

        mouseRelease(pressArea)
        tryCompare(highlight, "opacity", 0)
    }

    function test_canceledPressCompletesHighlight()
    {
        const highlight = findById("highlightRectangle")
        control.mouseArea = button
        control.alwaysCompleteHighlightAnimation = true

        // The pointer leaves the button before the highlight has appeared.
        mousePress(button)
        mouseMove(button, -10, -10)
        tryCompare(highlight, "opacity", 1)

        mouseRelease(button, -10, -10)
        tryCompare(highlight, "opacity", 0)
    }

    function test_longPressShowsRipple_data()
    {
        return [
            {tag: "mouse area", target: pressArea, centered: false, rippleX: 30, rippleY: 20},
            {tag: "button", target: button, centered: false, rippleX: 30, rippleY: 20},
            {tag: "centered", target: pressArea, centered: true, rippleX: 60, rippleY: 40}
        ]
    }

    function test_longPressShowsRipple(data)
    {
        control.mouseArea = data.target
        control.centered = data.centered

        mousePress(data.target, 30, 20)
        tryVerify(() => control.currentRipple !== null)

        const ripple = control.currentRipple
        tryCompare(ripple, "centerX", data.rippleX)
        tryCompare(ripple, "centerY", data.rippleY)

        // The release fades the ripple out and does not add a splash to it.
        mouseRelease(data.target, 30, 20)
        compare(rippleCount(), 1)
        tryCompare(control, "currentRipple", null)
        tryCompare(findById("highlightRectangle"), "opacity", 0)
    }

    function test_longPressShowsNoSplashAfterPointerReturns()
    {
        control.mouseArea = button

        mousePress(button, 30, 20)
        tryVerify(() => control.currentRipple !== null)

        // The button is not pressed while the pointer is outside of it, so the ripple goes away.
        mouseMove(button, -10, -10)
        tryCompare(control, "currentRipple", null)
        tryVerify(() => rippleCount() === 0)

        // The button is pressed again, but it is still the same long press.
        mouseMove(button, 30, 20)
        compare(button.pressed, true)

        mouseRelease(button, 30, 20)
        compare(rippleCount(), 0)
    }

    function test_clickSplashesAfterCanceledLongPress()
    {
        control.mouseArea = button

        mousePress(button, 30, 20)
        tryVerify(() => control.currentRipple !== null)

        mouseMove(button, -10, -10)
        mouseRelease(button, -10, -10)
        tryVerify(() => rippleCount() === 0)

        mouseClick(button, 30, 20)
        compare(rippleCount(), 1)
    }

    function test_clickSplashesAfterLongPressOfSignalSource()
    {
        control.mouseArea = signalSource

        signalSource.pressAndHold()
        verify(control.currentRipple !== null)

        signalSource.released()
        compare(control.currentRipple, null)
        tryVerify(() => rippleCount() === 0)

        signalSource.released()
        compare(rippleCount(), 1)
    }

    function test_clickSplashesRipple_data()
    {
        return [
            {
                tag: "mouse area",
                mouseArea: pressArea,
                item: pressArea,
                centered: false,
                rippleX: 30,
                rippleY: 20
            },
            {
                tag: "button",
                mouseArea: button,
                item: button,
                centered: false,
                rippleX: 30,
                rippleY: 20
            },
            {
                tag: "tap handler",
                mouseArea: tapHandler,
                item: tapItem,
                centered: false,
                rippleX: 30,
                rippleY: 20
            },
            {
                tag: "centered",
                mouseArea: pressArea,
                item: pressArea,
                centered: true,
                rippleX: 60,
                rippleY: 40
            }
        ]
    }

    function test_clickSplashesRipple(data)
    {
        control.mouseArea = data.mouseArea
        control.centered = data.centered

        mouseClick(data.item, 30, 20)
        const ripple = findById("ripple")
        tryCompare(ripple, "centerX", data.rippleX)
        tryCompare(ripple, "centerY", data.rippleY)
    }

    Component
    {
        id: effectWithoutMouseArea

        MaterialEffect
        {
            width: 120
            height: 80
        }
    }

    MouseArea
    {
        id: pressArea

        width: 120
        height: 80
    }

    AbstractButton
    {
        id: button

        y: 100
        width: 120
        height: 80
    }

    Item
    {
        id: tapItem

        y: 200
        width: 120
        height: 80

        TapHandler
        {
            id: tapHandler
        }
    }

    /** A source which has only signals: it does not tell whether it is pressed. */
    QtObject
    {
        id: signalSource

        signal pressAndHold()
        signal released()
    }
}
