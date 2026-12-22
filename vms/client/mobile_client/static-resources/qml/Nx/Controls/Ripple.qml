// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick 2.0

Item
{
    id: ripple

    property real centerX: 0
    property real centerY: 0
    property real size: 48
    property alias color: circle.color

    property int fadeInDuration: 200
    property int fadeOutDuration: 300

    /** The time for which the ripple of a splash grows. */
    property int scaleDuration: fadeInDuration + fadeOutDuration

    width: size
    height: size
    x: centerX - width / 2
    y: centerY - height / 2

    Rectangle
    {
        id: circle

        opacity: 0
        anchors.centerIn: parent
        height: width
        radius: width / 2

        NumberAnimation on width
        {
            id: sizeAnimation

            running: false
            from: 8
            to: size
            easing.type: Easing.InOutQuad
        }

        NumberAnimation on opacity
        {
            id: fadeInAnimation

            running: false
            to: 1.0
            duration: fadeInDuration
            easing.type: Easing.InOutQuad

            onStopped:
            {
                if (d.splashing)
                    ripple.fadeOut()
            }
        }

        NumberAnimation on opacity
        {
            id: fadeOutAnimation

            running: false
            to: 0.0
            duration: fadeOutDuration
            easing.type: Easing.InOutQuad

            onStopped: ripple.destroy()
        }
    }

    QtObject
    {
        id: d

        // A splash fades out by itself as soon as it has faded in.
        property bool splashing: false
    }

    function splash(x, y)
    {
        if (x != undefined && y != undefined)
        {
            centerX = x
            centerY = y
        }

        circle.opacity = 0
        circle.width = 8

        d.splashing = true
        sizeAnimation.duration = scaleDuration
        fadeInAnimation.start()
        sizeAnimation.start()
    }

    function fadeOut()
    {
        d.splashing = false
        fadeInAnimation.stop()
        fadeOutAnimation.start()
    }

    function fadeIn(x, y)
    {
        if (x != undefined && y != undefined)
        {
            centerX = x
            centerY = y
        }

        circle.opacity = 0
        circle.width = 8

        d.splashing = false
        sizeAnimation.duration = fadeInDuration
        fadeInAnimation.start()
        sizeAnimation.start()
    }
}
