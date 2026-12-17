// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQml

import Nx.Core
import Nx.Core.Items

// The scrubber mode of a timeline: the position is kept at `location` of the window from its
// latest end. Computes the window start which keeps it there, and the position to seek to when the
// window is scrolled, between the archive start and live. The timeline applies them.
QtObject
{
    id: scrubber

    required property real positionMs
    required property bool positionAtLive
    required property real durationMs
    required property real millisecondsPerPixel

    // The fraction of the window from its latest end.
    required property real location

    // The start of the archive, -1 if there is none; the bottom bound of the timeline otherwise.
    required property real archiveStartMs
    required property real bottomBoundMs

    // The earliest position.
    readonly property real minimumPositionMs: archiveStartMs >= 0 ? archiveStartMs : bottomBoundMs

    // From the window start to the position.
    readonly property real offsetMs: (1 - location) * durationMs

    // The window start which keeps the position at the scrubber.
    readonly property real windowStartMs: positionMs - offsetMs

    // The position to seek to for the specified time: between the archive start and live, at live
    // within half a pixel of it. Returns `{timeMs, atLive, unbounded}`, `unbounded` being true if
    // the time is the specified one, false if it was bounded.
    function seekTarget(timeMs)
    {
        const nowMs = NxGlobals.syncNowMs()
        const boundedTimeMs = MathUtils.bound(minimumPositionMs, timeMs, nowMs)

        // Live is the position at live, which is updated once per frame, so it stays at live
        // unless moved back.
        const liveMs = positionAtLive ? positionMs : nowMs
        const toleranceMs = Math.max(1, millisecondsPerPixel / 2)
        const atLive = boundedTimeMs >= liveMs - toleranceMs

        return {
            timeMs: atLive ? nowMs : boundedTimeMs,
            atLive: atLive,
            unbounded: boundedTimeMs === timeMs
        }
    }
}
