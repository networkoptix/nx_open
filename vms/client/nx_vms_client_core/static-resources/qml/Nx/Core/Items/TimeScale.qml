// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Shapes

import nx.vms.client.core.timeline as Timeline

// Time scale with ticks starting from the specified `edge` and labels next to them. Vertical (time
// goes upward) for the left and right edges, horizontal (time goes rightward) for the top and
// bottom ones. With LayoutMirroring, the left and right edges are swapped.
Item
{
    id: item

    property int edge: Qt.RightEdge

    readonly property bool vertical: edge === Qt.LeftEdge || edge === Qt.RightEdge

    property alias startTimeMs: d.startTimeMs
    property alias durationMs: d.durationMs
    readonly property real millisecondsPerPixel: durationMs / Math.max(d.length, 1)

    property alias timeZone: d.timeZone

    property color majorTickColor: item.textColor
    property real majorTickLength: 8

    property color minorTickColor: majorTickColor
    property real minorTickLength: 4
    property real minorTickOffset: 4

    property color transitionTickColor: majorTickColor

    // The minimum distance between minor ticks.
    property real minimumMinorSpacing: 12

    // The minimum distance between major ticks, where labels are put. By default it's derived from
    // the largest label extent along the scale, which keeps the labels from overlapping. Where a
    // daylight saving time change makes major ticks closer, one of the colliding labels is not
    // shown.
    property real minimumMajorSpacing: d.maximumLabelExtent + minimumLabelSpacing

    // The minimum gap between adjacent labels, used for the default `minimumMajorSpacing`.
    property real minimumLabelSpacing: 8

    property color textColor: "grey"
    property font font

    property alias locale: labelFormatter.locale

    property real spacing: 4

    property real labelOffset: Math.max(majorTickLength, minorTickLength + minorTickOffset)
        + spacing

    property int fadeDurationMs: 150

    readonly property alias labelFormatter: labelFormatter

    readonly property alias zoomLevel: d.majorTicksLevel

    property Component labelDelegate: Component
    {
        Text
        {
            id: label

            required property var modelData

            font: item.font
            color: item.textColor
            text: item.labelFormatter.tickLabel(
                modelData.timestampMs, d.timeZone, modelData.zoomLevel)

            // For the left edge with LayoutMirroring, Text mirrors the alignment itself.
            horizontalAlignment: item.vertical
                ? (item.edge === Qt.LeftEdge ? Qt.AlignLeft : Qt.AlignRight)
                : Qt.AlignHCenter
        }
    }

    // Position along the scale: y for a vertical scale, x for a horizontal one.
    function timeToPosition(timeMs)
    {
        const pos = (timeMs - startTimeMs) / millisecondsPerPixel
        return vertical ? (height - pos) : pos
    }

    function positionToTime(position)
    {
        const pos = vertical ? (height - position) : position
        return startTimeMs + pos * millisecondsPerPixel
    }

    Shape
    {
        id: shape

        width: item.width
        height: item.height

        ShapePath
        {
            id: majorTicks

            strokeColor: item.majorTickColor
            strokeWidth: 1
            fillColor: "transparent"
            capStyle: ShapePath.FlatCap
            pathHints: ShapePath.PathLinear

            PathMultiline
            {
                paths: d.majorTicks.filter(tickMs => !d.transitionTickSet.has(tickMs)).map(
                    (tickMs) => d.tick(tickMs, 0, item.majorTickLength))
            }
        }

        ShapePath
        {
            id: transitionTicks

            strokeColor: item.transitionTickColor
            strokeWidth: 1
            fillColor: "transparent"
            capStyle: ShapePath.FlatCap
            pathHints: ShapePath.PathLinear

            PathMultiline
            {
                paths: d.transitionTicks.map(
                    (tickMs) => d.tick(tickMs, 0, item.majorTickLength))
            }
        }

        ShapePath
        {
            id: minorTicks

            strokeColor: item.minorTickColor
            strokeWidth: 1
            fillColor: "transparent"
            capStyle: ShapePath.FlatCap
            pathHints: ShapePath.PathLinear

            PathMultiline
            {
                paths: d.minorTicks.map((tickMs) => d.tick(tickMs,
                    item.minorTickOffset, item.minorTickOffset + item.minorTickLength))
            }
        }
    }

    Component
    {
        id: labelHolderComponent

        Item
        {
            id: labelHolder

            property var modelData
            property Item label

            readonly property real position: item.timeToPosition(modelData.timestampMs)
            readonly property bool collides: d.collidingTickSet.has(modelData?.timestampMs)

            width: label?.width ?? 0
            height: label?.height ?? 0

            x:
            {
                if (!item.vertical)
                    return position - width / 2

                return d.effectiveEdge === Qt.RightEdge
                    ? (item.width - item.labelOffset - width)
                    : item.labelOffset
            }

            y:
            {
                if (item.vertical)
                    return position - height / 2

                return item.edge === Qt.TopEdge
                    ? item.labelOffset
                    : (item.height - item.labelOffset - height)
            }

            opacity: 0 //< Default state means the label is pooled or just created.

            states: [
                State
                {
                    name: "AddedInstantly"
                    PropertyChanges { labelHolder.opacity: 1 }
                },

                State
                {
                    name: "Added"
                    PropertyChanges { labelHolder.opacity: 1 }
                },

                State
                {
                    name: "Removed"
                    PropertyChanges { labelHolder.opacity: 0 }
                }
            ]

            transitions: [
                Transition
                {
                    to: "Added"
                    NumberAnimation { property: "opacity"; duration: item.fadeDurationMs }
                },

                Transition
                {
                    to: "Removed"
                    SequentialAnimation
                    {
                        NumberAnimation { property: "opacity"; duration: item.fadeDurationMs }
                        ScriptAction
                        {
                            script:
                            {
                                labelHolder.visible = false
                                d.labels.delete(labelHolder.modelData.timestampMs)

                                // Don't change state from a transition, delay it.
                                Qt.callLater(() => d.poolLabel(labelHolder))
                            }
                        }
                    }
                }
            ]
        }
    }

    FontMetrics
    {
        id: fontMetrics

        font: item.font
    }

    Timeline.ZoomCalculator
    {
        id: d

        length: item.vertical ? item.height : item.width
        minimumMinorSpacing: item.minimumMinorSpacing
        minimumMajorSpacing: item.minimumMajorSpacing

        readonly property int effectiveEdge:
        {
            if (!item.LayoutMirroring.enabled)
                return item.edge

            switch (item.edge)
            {
                case Qt.LeftEdge: return Qt.RightEdge
                case Qt.RightEdge: return Qt.LeftEdge
                default: return item.edge
            }
        }

        // The largest label size along the scale: the height for a vertical scale, the widest
        // label the formatter can produce otherwise. `fontMetrics.advanceWidth` is not notifying,
        // so an artificial dependency from `fontMetrics.font` is required.
        readonly property real maximumLabelExtent: item.vertical
            ? fontMetrics.height
            : (fontMetrics.font, Math.max(0, ...labelFormatter.tickLabelSamples.map(
                (label) => fontMetrics.advanceWidth(label))))

        property var transitionTickSet: new Set(d.transitionTicks)
        property var collidingTickSet: new Set(d.collidingTicks)

        property var labels: new Map()
        property var pooledLabels: []

        property real prevStartTimeMs: 0
        property real prevDurationMs: 0

        // A tick from `from` to `to` distance from the tick edge, as a polyline.
        function tick(timeMs, from, to)
        {
            const position = item.timeToPosition(timeMs)

            const point = (distance) =>
            {
                switch (d.effectiveEdge)
                {
                    case Qt.LeftEdge: return Qt.point(distance, position)
                    case Qt.RightEdge: return Qt.point(item.width - distance, position)
                    case Qt.TopEdge: return Qt.point(position, distance)
                    default: return Qt.point(position, item.height - distance)
                }
            }

            return [point(from), point(to)]
        }

        onMajorTicksChanged:
        {
            let newTicks = new Set(d.majorTicks)
            const oldTicks = [...d.labels.keys()]

            const isInserted = (timeMs) => (oldTicks.length > 0 && timeMs >= d.prevStartTimeMs
                && timeMs < (d.prevStartTimeMs + d.prevDurationMs))

            for (const timeMs of oldTicks)
            {
                const label = d.labels.get(timeMs)
                console.assert(label, `${label} label for ${timeMs}`)

                const start = item.vertical ? label.y : label.x
                const size = item.vertical ? label.height : label.width

                if (newTicks.has(timeMs))
                {
                    if (label.modelData.zoomLevel !== d.majorTicksLevel)
                        label.modelData = {timestampMs: timeMs, zoomLevel: d.majorTicksLevel}

                    label.state = isInserted(timeMs) ? "Added" : "AddedInstantly"
                    newTicks.delete(timeMs)
                }
                else if (start >= d.length || start + size <= 0)
                {
                    d.labels.delete(timeMs)
                    d.poolLabel(label)
                }
                else
                {
                    label.state = "Removed"
                }
            }

            for (const timeMs of newTicks.keys())
            {
                console.assert(!d.labels.has(timeMs))

                const modelData = {timestampMs: timeMs, zoomLevel: d.majorTicksLevel}
                ensureLabel(modelData).state = isInserted(timeMs) ? "Added" : "AddedInstantly"
            }

            d.prevStartTimeMs = d.startTimeMs
            d.prevDurationMs = d.durationMs
        }

        function ensureLabel(modelData)
        {
            const existing = pooledLabels.pop()
            if (existing)
            {
                existing.modelData = modelData
                existing.visible = true
                d.labels.set(modelData.timestampMs, existing)
                return existing
            }

            const labelHolder = labelHolderComponent.createObject(item, {modelData: modelData})
            if (item.labelDelegate)
            {
                labelHolder.label = item.labelDelegate.createObject(labelHolder, {
                    modelData: Qt.binding(() => labelHolder.modelData),
                    visible: Qt.binding(() => !labelHolder.collides)})
            }

            d.labels.set(modelData.timestampMs, labelHolder)
            return labelHolder
        }

        function poolLabel(labelHolder)
        {
            console.assert(d.labels.get(labelHolder.modelData?.timestampMs) !== labelHolder,
                `Attempted to pool ${labelHolder} which is in use`)

            labelHolder.visible = false
            labelHolder.state = ""
            pooledLabels.push(labelHolder)
        }
    }

    Timeline.LabelFormatter
    {
        id: labelFormatter
    }
}
