// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Items

import nx.vms.client.core

import "./Timeline" as Timeline

// A horizontal view of a DataTimeline, showing the same window. Expects the time scale of the
// timeline to be as tall as the proxy is wide, so they have the same scale. Scrolling and zooming
// the proxy changes the timeline window. Displays the timeline chunk bar, over the timeline
// background color.
Rectangle
{
    id: proxy

    required property DataTimeline timeline

    property bool interactive: timeline.interactive

    // Whether the user drags, pinches or wheel-scrolls the proxy, or presses a time marker.
    readonly property bool gestureActive: dragHandler.active || pinchHandler.active
        || wheelHandler.active || timeMarkers.pressed

    readonly property real startTimeMs: timeline.startTimeMs
    readonly property real durationMs: timeline.durationMs
    readonly property real millisecondsPerPixel: durationMs / Math.max(width, 1)

    implicitHeight: chunkBar.height + timeScale.height

    color: timeline.color

    // Scale with ticks and labels, under the chunk bar.
    TimeScale
    {
        id: timeScale

        y: chunkBar.height
        width: proxy.width
        height: timeMarkers.markerHeight
        clip: true

        edge: Qt.TopEdge
        minorTickOffset: 0
        spacing: 8 //< Between the major ticks and the labels.

        startTimeMs: proxy.startTimeMs
        durationMs: proxy.durationMs
        timeZone: proxy.timeline.timeZone

        font.pixelSize: 12
        font.weight: 400

        textColor: ColorTheme.colors.mobileTimeline.fullscreen.scale.labels
        majorTickColor: ColorTheme.colors.mobileTimeline.fullscreen.scale.ticks
        minorTickColor: ColorTheme.colors.mobileTimeline.fullscreen.scale.minorTicks
        transitionTickColor: ColorTheme.colors.mobileTimeline.fullscreen.scale.transitionTicks
    }

    // The chunk bar of the timeline, shown here turned clockwise, so its later times go
    // rightward. Its length is the height of the time scale of the timeline.
    Item
    {
        id: chunkBar

        width: proxy.width
        height: 8

        Item
        {
            id: chunkBarHost

            x: chunkBar.width
            width: chunkBar.height
            height: chunkBar.width

            rotation: 90
            transformOrigin: Item.TopLeft

            Component.onCompleted:
                proxy.timeline.chunkBarHost = chunkBarHost
        }
    }

    Timeline.HorizontalTimeMarkersLayer
    {
        id: timeMarkers

        anchors.fill: proxy

        timeScale: timeScale
        visible: !proxy.timeline.scrubberMode

        positionMs: proxy.timeline.positionMs
        positionAtLive: proxy.timeline.positionAtLive
        windowAtLive: proxy.timeline.windowAtLive

        // Not while a gesture is already in progress on the proxy.
        interactive: proxy.interactive && !tapHandler.pressed && !dragHandler.active
            && !pinchHandler.active && !proxy.timeline.scrubberMode

        pullInEnabled: proxy.timeline.pullInEnabled
        pullInThreshold: proxy.timeline.pullInThreshold

        markerWidth: proxy.timeline.timeScaleWidth

        onPressedChanged:
        {
            if (timeMarkers.pressed)
                kineticScroll.stop()
        }

        onPositionRequested: (timeMs) =>
            proxy.timeline.setPosition(timeMs)

        onScrollRequested: (timeMs) =>
            proxy.timeline.scrollTo(timeMs)
    }

    // The timeline must know it's being positioned, e.g. to show the preview meanwhile: by the
    // time marker, or by scrolling in the scrubber mode. The fling is measuring while dragged, so
    // it doesn't drop for a moment when a drag turns into a fling.
    Binding
    {
        target: proxy.timeline
        property: "externalPositioning"
        value: true
        when: timeMarkers.positioning || (proxy.timeline.scrubberMode
            && (dragHandler.active || pinchHandler.active
                || kineticScroll.state !== KineticAnimation.Stopped))
        restoreMode: Binding.RestoreValue
    }

    Timeline.ScrubberMarker
    {
        x: timeScale.x + (1 - proxy.timeline.scrubberLocation) * timeScale.width
        width: 1
        height: proxy.height

        visible: proxy.timeline.scrubberMode
    }

    // Scrolls the timeline when the time marker is dragged close to the proxy edges.
    Timeline.EdgeScroller
    {
        timeScale: timeScale

        // Not while the marker is only pressed, e.g. held near an edge.
        active: timeMarkers.positioning && timeMarkers.dragging
        scenePosition: timeMarkers.dragScenePosition
        outset: 0
        inset: 64

        onScrollRequested: (startTimeMs) =>
            proxy.timeline.setWindowStart(startTimeMs)
    }

    // Seeks new position when the proxy is tapped outside of the time markers.
    TapHandler
    {
        id: tapHandler

        acceptedButtons: Qt.LeftButton

        // Time markers are delivered the press first, so this handler doesn't take presses on
        // them. Taps do nothing in the scrubber mode.
        enabled: proxy.interactive && !timeMarkers.pressed && !proxy.timeline.scrubberMode

        onTapped: (point) =>
        {
            kineticScroll.stop()
            timeMarkers.seek(point.scenePosition)
        }
    }

    // Scrolls the timeline.
    DragHandler
    {
        id: dragHandler

        acceptedButtons: Qt.LeftButton

        // Being a QML subtype, this handler would otherwise be allowed to take a grab over
        // from the time marker drag handler. Time markers are delivered the press first.
        enabled: proxy.interactive && !pinchHandler.active && !timeMarkers.pressed
        maximumPointCount: 1
        dragThreshold: 4
        target: null

        property real dragStartTimeMs: 0

        function updatePosition(x)
        {
            const unbounded = proxy.timeline.setWindowStart(dragStartTimeMs
                - proxy.millisecondsPerPixel * (x - kineticScroll.startPosition.x))

            // In the scrubber mode the fling stops at the limits of the position. Not stopped
            // from inside of its own position change.
            if (!unbounded && proxy.timeline.scrubberMode
                && kineticScroll.state === KineticAnimation.Running)
            {
                Qt.callLater(() => kineticScroll.stop())
            }
        }

        onActiveChanged:
        {
            if (active)
            {
                dragStartTimeMs = proxy.startTimeMs
                kineticScroll.startMeasurement(centroid.position)
            }
            else
            {
                kineticScroll.finishMeasurement(centroid.position)
            }
        }

        onCentroidChanged:
        {
            if (active)
                kineticScroll.continueMeasurement(centroid.position)
        }

        onGrabChanged: (transition, eventPoint) =>
        {
            if (transition === PointerDevice.GrabPassive)
                kineticScroll.stop()
        }
    }

    KineticAnimation
    {
        id: kineticScroll

        onPositionChanged: (position) =>
            dragHandler.updatePosition(position.x)
    }

    // Zooms the timeline.
    PinchHandler
    {
        id: pinchHandler

        target: null
        enabled: proxy.interactive
        dragThreshold: 1

        onScaleChanged: (delta) =>
            proxy.timeline.zoom(1.0 / delta, timeScale.positionToTime(centroid.position.x))

        onTranslationChanged: (delta) =>
        {
            proxy.timeline.setWindowStart(
                proxy.startTimeMs - delta.x * proxy.millisecondsPerPixel)
        }

        onActiveChanged:
        {
            if (active)
                kineticScroll.stop()
        }
    }

    // Zooms the timeline.
    WheelHandler
    {
        id: wheelHandler

        enabled: proxy.interactive

        onWheel: (wheel) =>
        {
            proxy.timeline.zoom(Math.pow(2.0, -wheel.angleDelta.y / 1200.0),
                timeScale.positionToTime(wheel.x))
        }
    }
}
