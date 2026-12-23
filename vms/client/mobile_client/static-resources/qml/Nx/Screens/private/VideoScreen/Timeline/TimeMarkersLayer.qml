// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Items

// Current position line, internal time marker and external (header or footer) time marker.
// Must fill the parent of the parent of `timeScale`. The space there above the parent of
// `timeScale` (the timeline header) is for the external marker of a position ahead of the window,
// if it fits, and for the time marker extending there. So the markers are inside of the layer,
// except the time marker shifted aside while positioning: an item outside of the bounds of its
// parent can miss pointer events. The line is put into the parent of `timeScale`, to be stacked
// with the timeline content rather than with the markers.
Item
{
    id: layer

    required property TimeScale timeScale

    required property real positionMs
    required property bool positionAtLive
    required property bool windowAtLive

    property bool interactive: true

    // Whether external markers can be pulled in; otherwise they are only tappable.
    property bool pullInEnabled: true
    property alias pullInThreshold: hitArea.pullInThreshold

    property real markerWidth: 80
    property real externalMarkerHeight: 23

    property alias preciseExternalMarker: externalTimeMarker.precise

    readonly property alias markerHeight: timeMarker.implicitHeight

    readonly property alias isAhead: controller.isAhead
    readonly property alias isBehind: controller.isBehind
    readonly property alias isOutside: controller.isOutside

    readonly property real lineY: scaleArea.y + controller.linePosition

    // From the press on a draggable marker until release or cancellation.
    readonly property alias positioning: hitArea.positioning

    // The pointer pressed on any marker has moved past the drag threshold.
    readonly property alias dragging: hitArea.dragging

    // From the press on any marker until release or cancellation.
    readonly property alias pressed: hitArea.pressed

    readonly property alias dragScenePosition: hitArea.scenePosition

    signal positionRequested(real timeMs)
    signal scrollRequested(real timeMs)

    // Requests the position at the specified scene position, e.g. tapped outside of the markers.
    function seek(scenePosition)
    {
        controller.seek(scenePosition)
    }

    Component.onCompleted:
    {
        console.assert(timeScale.parent?.parent === parent,
            "The time markers layer must be a sibling of the parent of the time scale")
    }

    TimeMarkersController
    {
        id: controller

        timeScale: layer.timeScale
        positionMs: layer.positionMs
        positionAtLive: layer.positionAtLive
        windowAtLive: layer.windowAtLive

        onPositionRequested: (timeMs) =>
            layer.positionRequested(timeMs)

        onScrollRequested: (timeMs) =>
            layer.scrollRequested(timeMs)
    }

    // The time scale, in the layer coordinates: its parent is a sibling of the layer.
    Item
    {
        id: scaleArea

        readonly property Item scaleParent: layer.timeScale.parent

        x: scaleParent.x - layer.x + layer.timeScale.x
        y: scaleParent.y - layer.y + layer.timeScale.y
        width: layer.timeScale.width
        height: layer.timeScale.height
    }

    // A line to mark current position inside of the current timeline window.
    Rectangle
    {
        id: timeMarkerLine

        parent: layer.timeScale.parent

        color: ColorTheme.colors.mobileTimeline.timeMarker.background
        visible: layer.visible && !layer.isOutside //< Reparented, so hidden along explicitly.

        y: layer.timeScale.y + controller.linePosition
        width: parent.width
        height: 1
    }

    // Time marker to display position inside of the current timeline window.
    TimeMarker
    {
        id: timeMarker

        property real horizontalOffset: layer.positioning ? scaleArea.width : 0
        Behavior on horizontalOffset
        {
            enabled: !hitArea.pullInEnabled //< Shifted at once when pulled in.
            NumberAnimation { duration: 100 }
        }

        // The marker is shifted to avoid extending out of the layer. It may extend above the time
        // scale, into the header.
        readonly property real bottomOverflow:
            Math.max(0, layer.lineY + height * 0.5 - layer.height)
        readonly property real topOverflow: Math.max(0, height * 0.5 - layer.lineY)

        anchors.right: scaleArea.right
        anchors.rightMargin: horizontalOffset
        y: layer.lineY + timeMarkerLine.height * 0.5 - height * 0.5 + topOverflow - bottomOverflow
        width: layer.markerWidth

        // Reduced to avoid timeMarkerLine crossing the rounding arcs.
        topRoundingRadius: MathUtils.bound(0, height * 0.5 - topOverflow, roundingRadius)
        bottomRoundingRadius: MathUtils.bound(0, height * 0.5 - bottomOverflow, roundingRadius)

        relevant: !layer.isOutside

        labelFormatter: layer.timeScale.labelFormatter
        timeZone: layer.timeScale.timeZone
        positionMs: layer.positionMs
        live: controller.draggedAtLive
        liveHeight: externalTimeMarker.height //< As the Live marker: lower if precise.
        liveFont: externalTimeMarker.font
    }

    // Header or footer time marker to display position outside of the current timeline window.
    ExternalTimeMarker
    {
        id: externalTimeMarker

        // Unless it fits above the time scale, into the header, the header marker is put under the
        // top edge of the time scale.
        readonly property bool underCeiling: layer.isAhead && scaleArea.y < height

        anchors.bottom: layer.isAhead ? scaleArea.top : scaleArea.bottom
        anchors.bottomMargin: underCeiling ? -height : 0
        anchors.right: scaleArea.right
        anchors.rightMargin: timeMarker.horizontalOffset

        widthAtLive: timeMarker.width
        atTop: layer.isAhead

        // Unless precise, the marker ("Back" or "Live") is as high as the time marker.
        height: precise ? layer.externalMarkerHeight : timeMarker.implicitHeight
        topRoundingRadius: underCeiling ? 0 : timeMarker.roundingRadius
        bottomRoundingRadius: underCeiling ? timeMarker.roundingRadius : 0

        relevant: layer.isOutside

        labelFormatter: layer.timeScale.labelFormatter
        timeZone: layer.timeScale.timeZone
        // Unless precise, "Back" is displayed at live too, while the window is not at live.
        positionMs: layer.positionAtLive && (precise || layer.windowAtLive) ? -1 : layer.positionMs
    }

    // Interactive area of the currently displayed marker. It stays visible when the marker
    // switches between the internal and the external one, so the drag is not interrupted.
    TimelineDraggable
    {
        id: hitArea

        readonly property Item marker: layer.isOutside ? externalTimeMarker : timeMarker

        x: marker.x
        y: marker.y
        width: marker.width
        height: marker.height

        timeScale: layer.timeScale
        interactive: layer.interactive

        dragEnabled: controller.directlyDraggable || layer.pullInEnabled
        pullInEnabled: !controller.directlyDraggable && layer.pullInEnabled

        onPositioningChanged:
        {
            if (positioning)
                controller.startPositioning(pressPosition)
            else
                controller.finishPositioning()
        }

        onDragged: (position) =>
            controller.drag(position)

        onTapped:
            controller.tap()
    }
}
