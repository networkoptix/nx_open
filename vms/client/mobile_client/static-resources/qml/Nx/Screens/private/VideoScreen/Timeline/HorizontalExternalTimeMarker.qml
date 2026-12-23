// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Controls

// Left or right time marker of a horizontal timeline, displaying that the position is outside of
// the current timeline window: "Live", or "Back" with an arrow pointing to the marker edge.
Rectangle
{
    id: externalTimeMarker

    property bool relevant: true //< Should be set instead of `visible`. Safe to bind to.
    property real positionMs: -1 //< Negative for Live.

    // Whether the marker is at the right edge of the timeline, otherwise at the left one. The
    // arrow displayed with "Back" points to this edge.
    property bool atRight: true

    readonly property alias font: textItem.font

    visible: relevant
    color: ColorTheme.colors.mobileTimeline.timeMarker.background

    width: 56

    Row
    {
        anchors.centerIn: externalTimeMarker
        spacing: 2

        ColoredImage
        {
            anchors.verticalCenter: parent.verticalCenter

            sourcePath:
            {
                if (externalTimeMarker.positionMs < 0)
                    return "image://skin/16x16/Solid/play_arrow.svg"

                return externalTimeMarker.atRight
                    ? "image://skin/16x16/Outline/arrow_right.svg"
                    : "image://skin/16x16/Outline/arrow_left.svg"
            }

            sourceSize: Qt.size(16, 16)
            primaryColor: textItem.color
        }

        Text
        {
            id: textItem

            anchors.verticalCenter: parent.verticalCenter

            text: externalTimeMarker.positionMs < 0 ? "Live" : qsTr("Back")

            font.pixelSize: 12
            font.weight: Font.Medium
            color: ColorTheme.colors.mobileTimeline.timeMarker.text
        }
    }
}
