// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Items

// The state and the interaction logic of time markers of any orientation. A time markers layer
// places the markers and feeds the drags and taps of their interactive area here.
NxObject
{
    id: controller

    required property TimeScale timeScale

    required property real positionMs
    required property bool positionAtLive
    required property bool windowAtLive

    // Whether the marker is displayed where dragged beyond live, while the position is at live.
    readonly property bool draggedAtLive: positionAtLive && !isNaN(d.liveDraggedMs)

    // The time the marker and the line are displayed at: where the marker is dragged while the
    // position is at live, otherwise the position.
    readonly property real markerMs: draggedAtLive ? d.liveDraggedMs : positionMs

    readonly property bool isAhead: (positionAtLive && !draggedAtLive)
        || (markerMs >= timeScale.startTimeMs + timeScale.durationMs)

    readonly property bool isBehind: markerMs < timeScale.startTimeMs

    readonly property bool isOutside: isAhead || isBehind

    // Position of the current position line along `timeScale`, in its coordinates.
    readonly property real linePosition: timeScale.timeToPosition(markerMs)

    // The external marker displaying Live with the window at live is dragged directly, the other
    // external markers can only be pulled in.
    readonly property bool directlyDraggable: !isOutside || (positionAtLive && windowAtLive)

    signal positionRequested(real timeMs) //< -1 means live.
    signal scrollRequested(real timeMs) //< -1 means live.

    // To be called when positioning starts, with the press position along `timeScale`.
    function startPositioning(pressPosition)
    {
        d.liveDraggedMs = NaN

        // A marker pulled in follows the pointer: its line is somewhere outside of the window.
        if (!directlyDraggable)
        {
            d.grabOffset = 0
            return
        }

        // The position line keeps its offset from the pointer, so a press alone doesn't move it.
        // The Live marker is displayed at the window end, while live may be inside of the window:
        // its line is considered to be under the pointer instead, so it is dragged into the window
        // with the pointer. But not inside of the window, where the marker may overlap the scale:
        // at the window end there.
        const grabbedMs = isOutside
            ? Math.max(timeScale.positionToTime(pressPosition),
                timeScale.startTimeMs + timeScale.durationMs)
            : positionMs

        d.grabOffset = pressPosition - timeScale.timeToPosition(grabbedMs)
    }

    // To be called when positioning ends: the marker dragged to live is displayed at live then.
    function finishPositioning()
    {
        d.liveDraggedMs = NaN
    }

    // To be called when the pointer is dragged, with its position along `timeScale`.
    function drag(position)
    {
        d.dragTo(d.timeAt(position - d.grabOffset))
    }

    // To be called when the time scale is tapped outside of the markers, with the scene position.
    function seek(scenePosition)
    {
        const position = timeScale.mapFromItem(null, scenePosition)
        d.requestPosition(d.timeAt(timeScale.vertical ? position.y : position.x))
    }

    // To be called when a marker is tapped.
    function tap()
    {
        if (!isOutside)
            return

        scrollRequested(positionAtLive ? -1 : positionMs)
    }

    QtObject
    {
        id: d

        property real grabOffset: 0

        // While positioning at live, the time the marker is dragged to; NaN otherwise.
        property real liveDraggedMs: NaN

        function dragTo(timeMs)
        {
            if (!isLive(timeMs))
            {
                requestPosition(timeMs)
                liveDraggedMs = NaN //< After the request, not to display the marker at live.
                return
            }

            // Before the request, not to display the marker at live meanwhile.
            liveDraggedMs = timeMs === -1 ? NaN : timeMs
            requestPosition(-1)
        }

        // The time at the specified position along `timeScale`, or -1 for Live at the end of the
        // scale where the time is the latest, if the window is at live.
        function timeAt(position)
        {
            const timeScale = controller.timeScale
            const length = timeScale.vertical ? timeScale.height : timeScale.width

            // Distance from the end of the scale where the time is the latest.
            const toLatest = (p) => timeScale.vertical ? p : (length - p)

            // Don't let the time marker go outside of the window, except for Live.
            const minimumDistance = controller.windowAtLive ? 0 : 0.5
            const distance = MathUtils.bound(minimumDistance, toLatest(position), length - 1)

            return controller.windowAtLive && distance < 0.01
                ? -1
                : timeScale.positionToTime(toLatest(distance))
        }

        function isLive(timeMs)
        {
            return timeMs === -1 || timeMs >= NxGlobals.syncNowMs()
        }

        // Not the current time for live: it would be in the past by the time it is set.
        function requestPosition(timeMs)
        {
            controller.positionRequested(isLive(timeMs) ? -1 : timeMs)
        }
    }

    // The current time can pass the time the marker is held at beyond live.
    Connections
    {
        target: controller.timeScale.Window.window
        enabled: controller.draggedAtLive

        function onAfterAnimating()
        {
            if (!d.isLive(d.liveDraggedMs))
                d.dragTo(d.liveDraggedMs)
        }
    }
}
