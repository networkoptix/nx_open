// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Controls

import nx.vms.client.core.timeline

// Time marker, displaying position inside of the current timeline window.
Rectangle
{
    id: timeMarker

    property bool relevant: true //< Should be set instead of `visible`. Safe to bind to.
    property real positionMs: 0

    // Whether "Live" is displayed instead of the time, in a single line. The marker is
    // `liveHeight` high then.
    property bool live: false
    property real liveHeight: implicitHeight
    property alias liveFont: liveText.font

    required property LabelFormatter labelFormatter
    required property TimeZone timeZone

    property real margin: 11
    property real lineSpacing: 5
    property real roundingRadius: 6
    property real topRoundingRadius: roundingRadius
    property real bottomRoundingRadius: roundingRadius

    visible: relevant
    color: ColorTheme.colors.mobileTimeline.timeMarker.background

    width: 80
    implicitHeight: labelFormatter.amPm ? 46 : 38
    height: live ? liveHeight : implicitHeight

    topLeftRadius: LayoutMirroring.enabled ? 0 : topRoundingRadius
    topRightRadius: LayoutMirroring.enabled ? topRoundingRadius : 0
    bottomLeftRadius: LayoutMirroring.enabled ? 0 : bottomRoundingRadius
    bottomRightRadius: LayoutMirroring.enabled ? bottomRoundingRadius : 0

    Column
    {
        id: textLines

        visible: !timeMarker.live

        anchors.left: timeMarker.left
        anchors.leftMargin: timeMarker.margin
        anchors.right: timeMarker.right
        anchors.rightMargin: timeMarker.margin
        anchors.verticalCenter: timeMarker.verticalCenter
        spacing: timeMarker.lineSpacing

        readonly property var lines:
        {
            if (!timeMarker.relevant || timeMarker.live) //< Don't format lines when not needed.
                return []

            return timeMarker.labelFormatter.timeMarkerLines(timeMarker.positionMs,
                timeMarker.timeZone)
        }

        TextLineTightWrapper
        {
            visible: !!amPmTextLine.text
            anchors.right: textLines.right

            textItem: Text
            {
                id: amPmTextLine

                text: textLines.lines[2] ?? ""
                color: ColorTheme.colors.mobileTimeline.timeMarker.tertiaryText
                font.pixelSize: 8
                font.weight: Font.DemiBold
            }
        }

        TextLineTightWrapper
        {
            visible: !!timeTextLine.text
            anchors.right: textLines.right

            textItem: Text
            {
                id: timeTextLine

                text: textLines.lines[1] ?? ""
                color: ColorTheme.colors.mobileTimeline.timeMarker.text
                font.pixelSize: 14
                font.weight: Font.Medium
            }
        }

        TextLineTightWrapper
        {
            visible: !!dateTextLine.text
            anchors.right: textLines.right

            textItem: Text
            {
                id: dateTextLine

                text: textLines.lines[0] ?? ""
                color: ColorTheme.colors.mobileTimeline.timeMarker.secondaryText
                font.pixelSize: 12
                font.weight: Font.Normal
                font.letterSpacing: timeMarker.labelFormatter.amPm ? -0.25 : 0
            }
        }
    }

    Row
    {
        id: liveLabel

        visible: timeMarker.live

        anchors.right: timeMarker.right
        anchors.rightMargin: timeMarker.margin
        anchors.verticalCenter: timeMarker.verticalCenter
        spacing: 2

        ColoredImage
        {
            anchors.verticalCenter: liveLabel.verticalCenter

            sourcePath: "image://skin/16x16/Solid/play_arrow.svg"
            sourceSize: Qt.size(16, 16)
            primaryColor: liveText.color
        }

        Text
        {
            id: liveText

            anchors.verticalCenter: liveLabel.verticalCenter

            text: "Live"
            font.pixelSize: 12
            font.weight: Font.Medium
            color: ColorTheme.colors.mobileTimeline.timeMarker.text
        }
    }
}
