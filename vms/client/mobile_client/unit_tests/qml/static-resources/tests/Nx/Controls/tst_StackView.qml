// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.StackView"

    component: StackView
    {
        width: 200
        height: 200
    }

    /** A screen of the test itself, so that the test does not depend on the client screens. */
    readonly property url screenUrl: Qt.resolvedUrl("TestScreen.qml")

    /** The stack view has no implicit size: it is sized by its user. */
    function test_implicitSize()
    {
        compare(control.implicitWidth, 0)
        compare(control.implicitHeight, 0)
    }

    function test_pushScreen()
    {
        const screen = control.pushScreen(screenUrl, {text: "Pushed"})
        verify(!!screen, "Object exists")
        compare(control.depth, 1)
        compare(control.currentItem, screen)
        compare(screen.text, "Pushed")
    }

    function test_pushScreenIsImmediate()
    {
        control.pushEnter = enterTransition
        control.pushScreen(screenUrl, {})
        compare(control.busy, false)
    }

    function test_currentItemIsFocusedAfterTransition()
    {
        control.pushScreen(screenUrl, {})
        control.pushEnter = enterTransition

        const item = control.push(itemComponent)
        verify(!!item, "Object exists")
        compare(control.busy, true)

        // The focus is taken away during the transition.
        focusTarget.forceActiveFocus()
        verify(focusTarget.activeFocus)

        tryCompare(control, "busy", false)
        compare(item.activeFocus, true)
    }

    Component
    {
        id: itemComponent

        Item {}
    }

    Transition
    {
        id: enterTransition

        NumberAnimation
        {
            property: "opacity"
            from: 0
            to: 1
            duration: 100
        }
    }

    Item
    {
        id: focusTarget
    }
}
