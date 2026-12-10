// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Items

// Interactive area of a timeline item that can be tapped and dragged along `timeScale`.
// Must stay visible while dragged, otherwise the drag is cancelled; its geometry may change.
// Positions are along `timeScale`: y for a vertical one, x for a horizontal one.
//
// An item can also be "pulled in": the pointer must first travel `pullInThreshold` pixels towards
// the inside of the time window (towards the center of `timeScale`) before the drag starts.
// Until then, nothing is positioned and `dragged` is not emitted; when the threshold is crossed,
// positioning starts and `dragged` is emitted at once. If `pullInEnabled` becomes false meanwhile
// (e.g. the item comes into the window by itself), the pull-in turns into a regular drag from the
// current pointer position.
Item
{
    id: draggable

    required property TimeScale timeScale

    property bool interactive: true
    property bool dragEnabled: true

    // Whether a drag must be pulled in first.
    property bool pullInEnabled: false
    property real pullInThreshold: 64

    // From the press (or from crossing the pull-in threshold) until release or cancellation.
    readonly property alias positioning: d.positioning

    // From the drag start or a long press until the pull-in threshold is crossed, or release or
    // cancellation. (Internally the pull-in starts on press, but a tap is not reported as one.)
    readonly property bool pullingIn: d.pullingIn && (dragHandler.active
        || tapHandler.timeHeld >= tapHandler.longPressThreshold)

    // Pointer travel towards the inside of the time window relative to `pullInThreshold`, from 0
    // to 1, while pulling in; 0 otherwise.
    readonly property real pullInFraction: pullingIn ? d.pullInFraction : 0

    // The pointer has moved past the drag threshold.
    readonly property alias dragging: dragHandler.active

    // From the press until release or cancellation of a tap, a pull-in or a drag.
    readonly property bool pressed: tapHandler.pressed || d.pullingIn || positioning

    readonly property point scenePosition: dragHandler.centroid.scenePosition

    // Position of the press (or of the pointer when a pull-in turned into a regular drag) along
    // `timeScale`, in its coordinates.
    readonly property alias pressPosition: d.pressPosition

    // Emitted when the pointer moves while dragged, and when the time window moves under it.
    // `position` is along `timeScale`, in its coordinates.
    signal dragged(real position)

    signal tapped()

    // A disabled handler keeps its passive grab and isn't notified, so the gesture is ended here.
    onInteractiveChanged:
    {
        if (!interactive)
            d.reset()
    }

    onPullInEnabledChanged:
    {
        if (pullInEnabled || !d.pullingIn)
            return

        // Positioning starts before pulling in ends, so `pressed` stays true.
        if (dragEnabled)
        {
            d.pressPosition = d.pointerPosition()
            d.positioning = true
        }

        d.pullingIn = false
        d.pullInFraction = 0
    }

    TapHandler
    {
        id: tapHandler

        acceptedButtons: Qt.LeftButton
        enabled: draggable.interactive

        onTapped:
            draggable.tapped()
    }

    DragHandler
    {
        id: dragHandler

        acceptedButtons: Qt.LeftButton
        maximumPointCount: 1
        dragThreshold: 4
        target: null

        enabled: draggable.interactive
            && (d.positioning || d.pullingIn || draggable.dragEnabled)

        onActiveChanged:
        {
            if (!active)
                d.reset()
        }

        onCentroidChanged:
        {
            // Becoming active again after a cancellation doesn't restart positioning: no effect.
            if (d.pullingIn)
                d.updatePullIn()
            else if (active)
                d.emitDraggedIfPositioning()
        }

        onGrabChanged: (transition, eventPoint) =>
        {
            switch (transition)
            {
                case PointerDevice.GrabPassive:
                    d.pressPosition = d.alongScale(eventPoint.scenePressPosition)

                    if (draggable.pullInEnabled)
                    {
                        d.pullInDirection = d.pressPosition < d.scaleLength() / 2 ? 1 : -1
                        d.pullingIn = true
                    }
                    else
                    {
                        d.positioning = true
                    }
                    break

                case PointerDevice.UngrabPassive:
                case PointerDevice.CancelGrabPassive:
                    d.reset()
                    break
            }
        }
    }

    // While positioning, the time window may move under the pointer (e.g. following live): the
    // drag is re-applied, from the press position until the drag threshold is passed.
    // `enabled` is not bound to `positioning`: as the signal handling order is arbitrary,
    // such a binding may be updated too late.
    Connections
    {
        target: draggable.timeScale

        function onStartTimeMsChanged()
        {
            d.emitDraggedIfPositioning()
        }

        function onDurationMsChanged()
        {
            d.emitDraggedIfPositioning()
        }
    }

    QtObject
    {
        id: d

        property bool positioning: false
        property bool pullingIn: false
        property real pullInFraction: 0
        property int pullInDirection: 1 //< 1 is down or right, -1 is up or left.
        property real pressPosition: 0

        function alongScale(scenePosition)
        {
            const position = draggable.timeScale.mapFromItem(null, scenePosition)
            return draggable.timeScale.vertical ? position.y : position.x
        }

        function scaleLength()
        {
            const scale = draggable.timeScale
            return scale.vertical ? scale.height : scale.width
        }

        function pointerPosition()
        {
            return alongScale(dragHandler.centroid.scenePosition)
        }

        function emitDraggedIfPositioning()
        {
            if (positioning)
                draggable.dragged(dragHandler.active ? pointerPosition() : pressPosition)
        }

        function updatePullIn()
        {
            const position = pointerPosition()
            const travel = (position - pressPosition) * pullInDirection

            if (travel < draggable.pullInThreshold)
            {
                pullInFraction = MathUtils.bound(0, travel / draggable.pullInThreshold, 1)
                return
            }

            // Positioning starts before pulling in ends, so `pressed` stays true.
            positioning = true
            pullingIn = false
            pullInFraction = 0
            draggable.dragged(position)
        }

        function reset()
        {
            positioning = false
            pullingIn = false
            pullInFraction = 0
        }
    }
}
