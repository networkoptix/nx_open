// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Items

import nx.vms.client.core

// Scrolls a timeline while a dragged pointer is close to the edges of its time scale, faster
// closer to the edges and beyond them. Requests the scroll every frame while `active`.
NxObject
{
    id: scroller

    required property TimeScale timeScale

    // Whether the pointer is being dragged, e.g. a time marker.
    property bool active: false

    property point scenePosition

    // Lengths of the sensitive areas at the edges of the time scale, inside and outside of it.
    property real inset: 0
    property real outset: 64

    signal scrollRequested(real startTimeMs)

    onActiveChanged:
    {
        if (active)
            d.lastTimeMs = NxGlobals.syncNowMs()
    }

    ProximityScrollHelper
    {
        id: helper

        orientation: scroller.timeScale.vertical ? Qt.Vertical : Qt.Horizontal
        clipping: false
        baseVelocity: 10
        sensitiveAreaLength: scroller.inset + scroller.outset
    }

    Connections
    {
        id: d

        property real lastTimeMs: NxGlobals.syncNowMs()

        target: scroller.timeScale.Window.window
        enabled: scroller.active

        function onAfterAnimating()
        {
            // Advanced every frame, so time spent outside the sensitive area isn't accumulated
            // into the first scroll step inside it.
            const nowMs = NxGlobals.syncNowMs()
            const elapsedMs = nowMs - d.lastTimeMs
            d.lastTimeMs = nowMs

            const timeScale = scroller.timeScale
            const outset = scroller.outset

            const geometry = timeScale.vertical
                ? Qt.rect(0, -outset, timeScale.width, timeScale.height + outset * 2)
                : Qt.rect(-outset, 0, timeScale.width + outset * 2, timeScale.height)

            const velocity = helper.velocity(geometry,
                timeScale.mapFromItem(null, scroller.scenePosition))

            if (!velocity)
                return

            // Time goes upward in a vertical time scale.
            const deltaMs = (timeScale.vertical ? -velocity : velocity)
                * elapsedMs * timeScale.millisecondsPerPixel

            scroller.scrollRequested(timeScale.startTimeMs + deltaMs)
        }
    }
}
