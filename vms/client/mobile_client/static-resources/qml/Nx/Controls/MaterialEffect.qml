// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick 2.0

import Nx.Core.Effects

Item
{
    id: materialEffect

    property alias highlightColor: highlightRectangle.color
    property color rippleColor: highlightColor
    property real rippleSize: 48
    property var mouseArea: null
    property bool centered: false
    property bool rounded: false
    property real radius: rounded ? width / 2 : 0
    property bool alwaysCompleteHighlightAnimation: false

    /** The ripple of a long press, while the press lasts. */
    readonly property alias currentRipple: d.currentRipple

    layer.enabled: radius > 0
    layer.effect: MaskEffect
    {
        mask: Rectangle
        {
            width: materialEffect.width
            height: materialEffect.height
            radius: materialEffect.radius
        }
    }

    Connections
    {
        readonly property var mouseX: mouseArea?.mouseX ?? mouseArea?.pressX
        readonly property var mouseY: mouseArea?.mouseY ?? mouseArea?.pressY

        target: mouseArea
        ignoreUnknownSignals: true

        function onPressedChanged()
        {
            if (mouseArea.pressed)
            {
                fadeOutAnimation.stop()
                fadeInAnimation.start()
                return
            }

            if (d.currentRipple)
            {
                fadeOutAnimation.duration = d.currentRipple.fadeOutDuration
                d.currentRipple.fadeOut()
                d.currentRipple = null
            }
            else
            {
                fadeOutAnimation.duration = 500
            }

            if (alwaysCompleteHighlightAnimation)
                fadeInAnimation.complete()
            else
                fadeInAnimation.stop()
            fadeOutAnimation.start()
        }

        function onPressAndHold()
        {
            d.pressHasRipple = true
            d.currentRipple = rippleComponent.createObject(materialEffect)
            d.currentRipple.fadeInDuration = 400

            if (centered || mouseX == undefined || mouseY == undefined)
                d.currentRipple.fadeIn(width / 2, height / 2)
            else
                d.currentRipple.fadeIn(mouseX, mouseY)
        }

        function releaseAt(x, y)
        {
            if (d.currentRipple)
            {
                fadeOutAnimation.duration = d.currentRipple.fadeOutDuration
                d.currentRipple.fadeOut()
                d.currentRipple = null
            }
            else if (!d.pressHasRipple)
            {
                var ripple = rippleComponent.createObject(materialEffect)
                fadeOutAnimation.duration = ripple.scaleDuration
                if (centered || x === undefined || y === undefined)
                    ripple.splash(width / 2, height / 2)
                else
                    ripple.splash(x, y)
            }

            d.pressHasRipple = false
            fadeInAnimation.complete()
            fadeOutAnimation.start()
        }

        function onReleased() { releaseAt(mouseX, mouseY) }

        function onCanceled() { d.pressHasRipple = false }

        function onTapped(eventPoint, button)
        {
            releaseAt(eventPoint.position.x, eventPoint.position.y)
        }
    }

    Rectangle
    {
        id: highlightRectangle

        anchors.fill: parent
        color: "#33ffffff"
        opacity: 0

        SequentialAnimation
        {
            id: fadeInAnimation

            PauseAnimation
            {
                duration: 100
            }
            NumberAnimation
            {
                target: highlightRectangle
                property: "opacity"
                to: 1.0
                duration: 100
                easing.type: Easing.InOutQuad
            }
        }

        NumberAnimation on opacity
        {
            id: fadeOutAnimation

            running: false
            to: 0.0
            duration: 500
            easing.type: Easing.InOutQuad
        }
    }

    QtObject
    {
        id: d

        property Ripple currentRipple: null

        // A button reports the end of a press before the release, so the ripple of a long press
        // is already gone at the release, which would show a splash instead. The flag lasts till
        // the release or the cancel: a button is pressed again when the pointer returns to it.
        property bool pressHasRipple: false
    }

    Component
    {
        id: rippleComponent

        Ripple
        {
            id: ripple

            size: rippleSize
            color: rippleColor
        }
    }
}
