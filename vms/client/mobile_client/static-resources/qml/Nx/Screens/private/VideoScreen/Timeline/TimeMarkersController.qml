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

    readonly property bool isAhead: positionAtLive
        || (positionMs >= timeScale.startTimeMs + timeScale.durationMs)

    readonly property bool isBehind: positionMs < timeScale.startTimeMs

    readonly property bool isOutside: isAhead || isBehind

    // Position of the current position line along `timeScale`, in its coordinates.
    readonly property real linePosition: timeScale.timeToPosition(positionMs)

    // The external marker displaying Live with the window at live is dragged directly, the other
    // external markers can only be pulled in.
    readonly property bool directlyDraggable: !isOutside || (positionAtLive && windowAtLive)

    signal positionRequested(real timeMs) //< -1 means live.
    signal scrollRequested(real timeMs) //< -1 means live.

    // To be called when positioning starts, with the press position along `timeScale`.
    function startPositioning(pressPosition)
    {
        // The position line keeps its offset from the pointer, so a press alone doesn't move it.
        // A marker pulled in follows the pointer: its line is somewhere outside of the window.
        d.grabOffset = directlyDraggable ? (pressPosition - linePosition) : 0
    }

    // To be called when the pointer is dragged, with its position along `timeScale`.
    function drag(position)
    {
        d.requestPositionAt(position - d.grabOffset)
    }

    // To be called when the time scale is tapped outside of the markers, with the scene position.
    function seek(scenePosition)
    {
        const position = timeScale.mapFromItem(null, scenePosition)
        d.requestPositionAt(timeScale.vertical ? position.y : position.x)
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

        // Requests the time at the specified position along `timeScale`, or Live at the end of
        // the scale where the time is the latest, if the window is at live.
        function requestPositionAt(position)
        {
            const timeScale = controller.timeScale
            const length = timeScale.vertical ? timeScale.height : timeScale.width

            // Distance from the end of the scale where the time is the latest.
            const toLatest = (p) => timeScale.vertical ? p : (length - p)

            // Don't let the time marker go outside of the window, except for Live.
            const minimumDistance = controller.windowAtLive ? 0 : 0.5
            const distance = MathUtils.bound(minimumDistance, toLatest(position), length - 1)

            // Not the current time for live: it would be in the past by the time it is set.
            controller.positionRequested(controller.windowAtLive && distance < 0.01
                ? -1 //< Live.
                : timeScale.positionToTime(toLatest(distance)))
        }
    }
}
