// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Controls

import nx.vms.client.core.timeline

// Header or footer time marker, displaying position outside of the current timeline window.
Rectangle
{
    id: externalTimeMarker

    property bool relevant: true //< Should be set instead of `visible`. Safe to bind to.
    property real positionMs: -1

    required property LabelFormatter labelFormatter
    required property TimeZone timeZone

    required property real widthAtLive

    // Whether a position other than live is displayed precisely, as a date and time, with the
    // marker width fitting the text. Otherwise it is displayed as "Back", with the width as at
    // live.
    property bool precise: true

    // Whether the marker is at the top edge of the timeline, otherwise at the bottom one. The
    // arrow displayed with "Back" points to this edge.
    property bool atTop: true

    property real margin: 12
    property real topRoundingRadius: 6
    property real bottomRoundingRadius: 0

    readonly property alias font: textItem.font

    visible: relevant
    color: ColorTheme.colors.mobileTimeline.timeMarker.background

    width: positionMs < 0 || !precise
        ? widthAtLive
        : (textItem.implicitWidth + margin * 2)

    height: 23

    topLeftRadius: LayoutMirroring.enabled ? 0 : topRoundingRadius
    topRightRadius: LayoutMirroring.enabled ? topRoundingRadius : 0
    bottomLeftRadius: LayoutMirroring.enabled ? 0 : bottomRoundingRadius
    bottomRightRadius: LayoutMirroring.enabled ? bottomRoundingRadius : 0

    Text
    {
        id: textItem

        anchors.right: externalTimeMarker.right
        anchors.rightMargin: externalTimeMarker.margin
        anchors.verticalCenter: externalTimeMarker.verticalCenter

        width: Math.min(implicitWidth, externalTimeMarker.width - externalTimeMarker.margin * 2)

        text:
        {
            if (!externalTimeMarker.relevant)
                return ""

            if (externalTimeMarker.positionMs < 0)
                return "Live"

            if (!externalTimeMarker.precise)
                return qsTr("Back")

            return externalTimeMarker.labelFormatter.externalTimeMarker(
                externalTimeMarker.positionMs, externalTimeMarker.timeZone)
        }

        font.pixelSize: 12
        font.weight: externalTimeMarker.precise ? Font.Normal : Font.Medium
        color: ColorTheme.colors.mobileTimeline.timeMarker.text
        verticalAlignment: Qt.AlignVCenter
    }

    ColoredImage
    {
        id: iconItem

        visible: externalTimeMarker.positionMs < 0 || !externalTimeMarker.precise

        anchors.right: textItem.left
        anchors.rightMargin: 2
        anchors.verticalCenter: externalTimeMarker.verticalCenter

        sourcePath:
        {
            if (externalTimeMarker.positionMs < 0)
                return "image://skin/16x16/Solid/play_arrow.svg"

            return externalTimeMarker.atTop
                ? "image://skin/16x16/Outline/arrow_up.svg"
                : "image://skin/16x16/Outline/arrow_down.svg"
        }

        sourceSize: Qt.size(16, 16)
        primaryColor: textItem.color
    }
}
