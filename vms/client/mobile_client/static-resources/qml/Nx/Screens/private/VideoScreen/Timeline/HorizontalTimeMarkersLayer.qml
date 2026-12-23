// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Items

// Current position line, time marker and external (left or right) time marker of a horizontal
// timeline. Must fill the parent of `timeScale`. The line crosses the whole layer, the markers are
// put over `timeScale` and raised above the layer while positioning.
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
    property real externalMarkerHeight: markerHeight

    readonly property alias markerHeight: timeMarker.implicitHeight

    readonly property alias isAhead: controller.isAhead
    readonly property alias isBehind: controller.isBehind
    readonly property alias isOutside: controller.isOutside

    readonly property real lineX: timeScale.x + controller.linePosition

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

    // A line to mark current position inside of the current timeline window.
    Rectangle
    {
        id: timeMarkerLine

        color: ColorTheme.colors.mobileTimeline.timeMarker.background
        visible: !layer.isOutside

        x: layer.lineX
        width: 1
        height: layer.height
    }

    // Time marker to display position inside of the current timeline window.
    TimeMarker
    {
        id: timeMarker

        // Raised above the layer while positioning, not to be covered by the finger.
        property real verticalOffset: layer.positioning
            ? (layer.timeScale.y + layer.timeScale.height)
            : 0

        Behavior on verticalOffset
        {
            enabled: !hitArea.pullInEnabled //< Shifted at once when pulled in.
            NumberAnimation { duration: 100 }
        }

        // The marker is shifted to avoid extending out of the layer to the left or to the right.
        readonly property real leftOverflow: Math.max(0, width * 0.5 - layer.lineX)
        readonly property real rightOverflow:
            Math.max(0, layer.lineX + width * 0.5 - layer.width)

        x: layer.lineX + timeMarkerLine.width * 0.5 - width * 0.5 + leftOverflow - rightOverflow
        y: layer.timeScale.y + layer.timeScale.height - height - verticalOffset
        width: layer.markerWidth

        // Rounded at the top. Reduced to avoid timeMarkerLine crossing the rounding arcs.
        topLeftRadius: MathUtils.bound(0, width * 0.5 - leftOverflow, roundingRadius)
        topRightRadius: MathUtils.bound(0, width * 0.5 - rightOverflow, roundingRadius)
        bottomLeftRadius: 0
        bottomRightRadius: 0

        relevant: !layer.isOutside

        labelFormatter: layer.timeScale.labelFormatter
        timeZone: layer.timeScale.timeZone
        positionMs: layer.positionMs
        live: controller.draggedAtLive
        liveHeight: externalTimeMarker.height //< As the Live marker.
        liveFont: externalTimeMarker.font
    }

    // Left or right time marker to display position outside of the current timeline window.
    HorizontalExternalTimeMarker
    {
        id: externalTimeMarker

        x: layer.isAhead ? (layer.width - width) : 0
        y: layer.timeScale.y + layer.timeScale.height - height - timeMarker.verticalOffset

        atRight: layer.isAhead
        height: layer.externalMarkerHeight

        // Rounded at the top, on the side away from the layer edge.
        topLeftRadius: layer.isAhead ? timeMarker.roundingRadius : 0
        topRightRadius: layer.isAhead ? 0 : timeMarker.roundingRadius
        bottomLeftRadius: 0
        bottomRightRadius: 0

        relevant: layer.isOutside
        // "Back" is displayed at live too, while the window is not at live.
        positionMs: layer.positionAtLive && layer.windowAtLive ? -1 : layer.positionMs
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
