// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls

import Nx.Core
import Nx.Items

Popup
{
    id: control

    property alias chunkProvider: calendar.chunkProvider
    property alias allCamerasPeriodStorage: calendar.allCamerasPeriodStorage
    property alias position: calendar.position
    property alias timeZone: calendar.timeZone
    property alias horizontal: calendar.horizontal
    property alias maximumWidth: calendar.maximumWidth
    property alias maximumHeight: calendar.maximumHeight

    readonly property int animationDuration: 200

    signal periodPicked(real startTimeMs, real durationMs)
    signal positionPicked(real positionMs)

    modal: true

    implicitWidth: contentItem.implicitWidth
    implicitHeight: contentItem.implicitHeight
    y: parent.height - implicitHeight

    padding: 0
    topPadding: 0
    bottomPadding: 0

    background: null

    Overlay.modal: Rectangle
    {
        color: ColorTheme.transparent(ColorTheme.colors.dark5, 0.4)
        Behavior on opacity { NumberAnimation { duration: control.animationDuration } }
    }

    contentItem: RedesignedArchiveCalendar
    {
        id: calendar
        layer.enabled: true

        onPeriodPicked: (startTimeMs, durationMs) =>
        {
            control.periodPicked(startTimeMs, durationMs)
            control.close()
        }

        onPositionPicked: (positionMs) =>
        {
            control.positionPicked(positionMs)
            control.close()
        }

        onCloseClicked: control.close()
    }

    enter: Transition
    {
        ParallelAnimation
        {
            NumberAnimation
            {
                property: "opacity"
                duration: control.animationDuration
                easing.type: Easing.OutCubic
                to: 1.0
            }

            NumberAnimation
            {
                target: contentItem
                property: control.horizontal ? "x" : "y"
                duration: control.animationDuration
                easing.type: Easing.OutCubic
                from: control.horizontal ? -56 : 56
                to: 0
            }
        }
    }

    exit: Transition
    {
        ParallelAnimation
        {
            NumberAnimation
            {
                property: "opacity"
                duration: control.animationDuration
                easing.type: Easing.OutCubic
                to: 0.0
            }

            NumberAnimation
            {
                target: contentItem
                property: control.horizontal ? "x" : "y"
                duration: control.animationDuration
                easing.type: Easing.OutCubic
                from: 0
                to: control.horizontal ? -56 : 56
            }
        }
    }

    // Reset before the enter transition, so the calendar slides in already showing the position.
    onAboutToShow: calendar.resetToCurrentPosition()

    onOpened: contentItem.forceActiveFocus()
}
