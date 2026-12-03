// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls

import Nx.Core
import Nx.Items

// Hours and minutes wheels, with the AM/PM wheel for the 12-hour time.
Item
{
    id: control

    // The time is 24-hour regardless of the displayed format.
    property int hour: 0
    property int minute: 0
    property bool amPmTime: false
    property var locale: Qt.locale()
    property color backgroundColor: ColorTheme.colors.dark9

    readonly property real rowHeight: 60

    // The user turned the wheels. The hour is 24-hour.
    signal timeEdited(int hour, int minute)

    implicitWidth: 280
    implicitHeight: rowHeight * 3

    onHourChanged: d.updateWheels()
    onMinuteChanged: d.updateWheels()
    onAmPmTimeChanged:
    {
        // The wheel resets its index on the model change: ignore it until the wheels are updated.
        d.updating = true
        d.hoursCount = amPmTime ? 12 : 24
        Qt.callLater(d.updateWheels)
    }

    Component.onCompleted:
    {
        d.completed = true
        d.updateWheels()
    }

    component Wheel: Tumbler
    {
        property var format: (value) => String(value).padStart(2, "0")

        width: highlight.width / (control.amPmTime ? 3 : 2)
        height: control.height
        visibleItemCount: 3
        wrap: true

        onCurrentIndexChanged: d.updateTime()

        delegate: Text
        {
            // Tumbler attached properties require the index to be declared with required ones.
            required property int index
            required property int modelData

            text: Tumbler.tumbler.format(modelData)
            font.pixelSize: 40
            font.weight: Font.Medium
            font.letterSpacing: -0.4
            color: ColorTheme.colors.light4
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            opacity: 1.0 - Math.min(Math.abs(Tumbler.displacement), 1) * 0.6
        }
    }

    QtObject
    {
        id: d

        // The wheels are being set up from the time, their changes are not edits.
        property bool updating: true
        property int hoursCount: control.amPmTime ? 12 : 24
        property bool completed: false

        function updateWheels()
        {
            if (!completed)
                return

            updating = true
            hoursTumbler.currentIndex = control.amPmTime ? control.hour % 12 : control.hour
            amPmTumbler.currentIndex = control.hour < 12 ? 0 : 1
            minutesTumbler.currentIndex = control.minute
            updating = false
        }

        function updateTime()
        {
            if (updating)
                return

            const hour = control.amPmTime
                ? hoursTumbler.currentIndex + 12 * amPmTumbler.currentIndex
                : hoursTumbler.currentIndex

            control.timeEdited(hour, minutesTumbler.currentIndex)
        }
    }

    Rectangle
    {
        id: highlight

        anchors.centerIn: parent
        width: 240
        height: control.rowHeight
        radius: 8
        color: ColorTheme.colors.dark14
    }

    Row
    {
        anchors.centerIn: parent

        Wheel
        {
            id: hoursTumbler

            model: d.hoursCount
            format: (value) => control.amPmTime
                ? String(value === 0 ? 12 : value)
                : String(value).padStart(2, "0")
        }

        Wheel
        {
            id: minutesTumbler
            model: 60
        }

        Wheel
        {
            id: amPmTumbler

            visible: control.amPmTime
            model: 2
            wrap: false
            format: (value) => value === 0 ? control.locale.amText : control.locale.pmText
        }
    }

    // The rows above and below the current one fade into the background.
    GradientShadow
    {
        anchors.top: parent.top
        width: control.width
        height: control.rowHeight
        from: control.backgroundColor
        to: "transparent"
    }

    GradientShadow
    {
        anchors.bottom: parent.bottom
        width: control.width
        height: control.rowHeight
        from: "transparent"
        to: control.backgroundColor
    }
}
