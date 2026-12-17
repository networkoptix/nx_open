// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Window

import Nx.Core
import Nx.Core.Controls
import Nx.Core.Items

import nx.vms.client.core
import nx.vms.client.core.timeline as Timeline
import nx.vms.client.mobile.timeline as Timeline

import "./Timeline" as Timeline

Rectangle
{
    id: timeline

    enum Mode
    {
        Normal,
        Fullscreen //< Only the chunk bar and the time scale, over a translucent background.
    }

    property int mode: DataTimeline.Normal

    property real positionMs: NxGlobals.syncNowMs()
    property bool positionAtLive: true //< Position marker is at live.
    readonly property bool positioning: timeMarkers.positioning || externalPositioning
        || content.scrubbing

    // Whether the position is being dragged in another view of the timeline.
    property bool externalPositioning: false

    // Whether the position is kept at `scrubberLocation` fraction of the time scale from its top:
    // the window follows the position, and scrolling the window seeks. A scrubber marker is shown
    // there instead of the time markers.
    property bool scrubberMode: false
    property real scrubberLocation: 0.5

    readonly property alias startTimeMs: timeScale.startTimeMs
    readonly property alias durationMs: timeScale.durationMs
    readonly property real endTimeMs: startTimeMs + durationMs
    property bool windowAtLive: true //< Window end is at live.

    property alias timeZone: timeScale.timeZone
    readonly property alias labelFormatter: timeScale.labelFormatter

    property ChunkProvider chunkProvider

    property alias objectsType: objects.objectsType
    property string textFilter: ""
    property alias tileHeight: objects.tileHeight
    property alias tileSpacing: objects.spacing

    property real zoomMultiplier: 1.5

    property real minimumDurationMs: 500

    readonly property real defaultDurationMs: 24 * 60 * 60 * 1000

    readonly property alias bottomBoundMs: d.bottomBoundMs

    // An item of another view of the timeline to show the chunk bar in, instead of the timeline:
    // the chunk bar, with its loading indication, is reparented there to fill it, with the later
    // times upward, in the scale of the timeline. Back in the timeline when the item is gone.
    property Item chunkBarHost: null

    property real timeScaleWidth: 76

    property bool interactive: true

    // Whether external time markers can be pulled in into the window by dragging them inwards for
    // `pullInThreshold` pixels; otherwise they are only tappable.
    property bool pullInEnabled: true
    property real pullInThreshold: 64

    // Whether the user drags, pinches or wheel-scrolls the timeline, or presses a time marker.
    readonly property bool gestureActive: dragHandler.active || pinchHandler.active
        || wheelHandler.active || timeMarkers.pressed

    signal detailsRequested(Timeline.MultiObjectData data, Item item)

    // The width of the chunk bar and the time scale: the whole width in the fullscreen mode.
    implicitWidth: timeScale.width

    color: mode === DataTimeline.Fullscreen
        ? ColorTheme.colors.mobileTimeline.fullscreen.background
        : ColorTheme.colors.mobileTimeline.background

    onScrubberModeChanged:
    {
        content.cancelAnimations()

        if (scrubberMode)
        {
            windowAtLive = false
            timeScale.startTimeMs = scrubber.windowStartMs
        }
        else
        {
            setWindowStart(timeScale.startTimeMs) //< Back into the normal bounds.
        }
    }

    // Whether the current window contains the specified time.
    function contains(timeMs)
    {
        return timeMs >= startTimeMs && (windowAtLive || timeMs < (startTimeMs + durationMs))
    }

    // Perform animated scroll to align the center of the window with the specified time. -1 means
    // live: the window ends at live then, and follows it.
    function scrollTo(timeMs)
    {
        const nowMs = NxGlobals.syncNowMs()
        const scrollToLive = timeMs === -1
        if (scrollToLive)
            timeMs = nowMs

        content.cancelAnimations()

        timeMs = Math.min(timeMs,
            nowMs + animatedScroll.duration - timeScale.durationMs / 2.0)

        animatedScroll.toLive = scrollToLive
        animatedScroll.from = startTimeMs
        animatedScroll.to = timeMs - durationMs / 2.0
        timeline.windowAtLive = false

        animatedScroll.start()
    }

    // Change current position and, if it's outside of the window, perform animated scroll to align
    // the center of the window with the new position. -1 means live, as does any time from now on.
    // Doesn't scroll in the scrubber mode: there the window follows any position change by
    // itself. The position is in whole milliseconds, as the player plays it.
    function setPosition(timeMs)
    {
        const nowMs = NxGlobals.syncNowMs()
        if (timeMs === -1 || timeMs >= nowMs)
        {
            positionMs = nowMs
            positionAtLive = true
        }
        else
        {
            positionAtLive = false
            positionMs = Math.round(timeMs)
        }

        if (!scrubberMode && !contains(positionMs))
            scrollTo(positionAtLive ? -1 : positionMs)
    }

    // Perform animated scroll and zoom into the specified window.
    function setWindow(newStartTimeMs, newDurationMs)
    {
        const nowMs = NxGlobals.syncNowMs()
        content.cancelAnimations()

        if (scrubberMode)
        {
            timeScale.durationMs = MathUtils.bound(
                timeline.minimumDurationMs, newDurationMs, nowMs - timeline.bottomBoundMs)
            content.scrubTo(newStartTimeMs + scrubber.offsetMs) //< The time at the scrubber.
            return
        }

        newStartTimeMs = Math.max(newStartTimeMs, timeline.bottomBoundMs)
        newDurationMs = Math.max(newDurationMs, timeline.minimumDurationMs)

        if (newStartTimeMs + newDurationMs >= nowMs)
        {
            newDurationMs = Math.max(timeline.minimumDurationMs, nowMs - newStartTimeMs)
            newStartTimeMs = Math.max(timeline.bottomBoundMs, nowMs - newDurationMs)
            animatedScroll.toLive = true
        }

        animatedScroll.from = startTimeMs
        animatedScroll.to = newStartTimeMs
        animatedZoom.from = durationMs
        animatedZoom.to = newDurationMs
        timeline.windowAtLive = false

        animatedScroll.start()
        animatedZoom.start()
    }

    // If the current position is outside of the current window, perform instant scroll to align
    // the closest edge of the window with the current position.
    function followPosition()
    {
        if (scrubberMode)
            return //< The window follows the position by itself.

        if (positionAtLive)
        {
            windowAtLive = true
        }
        else if (positionMs >= endTimeMs)
        {
            timeScale.startTimeMs = positionMs - durationMs + 1
        }
        else if (positionMs < startTimeMs)
        {
            windowAtLive = false
            timeScale.startTimeMs = positionMs
        }
    }

    // Perform instant scroll to start the window at the specified time, bounded by the bottom
    // bound and live. Stops the animated scroll and zoom. Returns true if the window starts at the
    // specified time, false if the start was bounded.
    function setWindowStart(newStartTimeMs)
    {
        content.cancelWindowAnimations()
        return content.setWindowStart(newStartTimeMs)
    }

    // Perform instant zoom by the specified factor around the pivot time, which keeps its place in
    // the window. The default pivot is the current position if it is within the window. Otherwise
    // the zoom is performed at live if the window is at live, or around its center. In the
    // scrubber mode the zoom is around the position, which is kept. The animated scroll and zoom
    // go on, e.g. through a resize.
    function zoom(factor, pivotMs)
    {
        if (factor <= 0.001)
            return

        const nowMs = NxGlobals.syncNowMs()
        const newDurationMs = Math.max(timeline.minimumDurationMs,
            Math.min(nowMs - timeline.bottomBoundMs, timeScale.durationMs * factor))

        if (timeline.scrubberMode)
        {
            timeScale.durationMs = newDurationMs //< The window follows, without a seek.
            return
        }

        if (pivotMs === undefined && !timeline.positionAtLive
            && timeline.contains(timeline.positionMs))
        {
            pivotMs = timeline.positionMs
        }

        if (pivotMs === undefined && timeline.windowAtLive)
        {
            timeScale.durationMs = newDurationMs
            timeScale.startTimeMs = nowMs - timeScale.durationMs
            return
        }

        if (pivotMs === undefined)
            pivotMs = timeScale.startTimeMs + timeScale.durationMs / 2.0

        const pivotFraction = (pivotMs - timeScale.startTimeMs) / timeScale.durationMs
        timeline.windowAtLive = false

        timeScale.durationMs = newDurationMs
        content.setWindowStart(pivotMs - pivotFraction * timeScale.durationMs)
    }

    function invalidateData(timestampMs)
    {
        objects.invalidateData(timestampMs)
    }

    // Header bar with the current view date range. Not shown in the fullscreen mode.
    Rectangle
    {
        id: header

        visible: timeline.mode !== DataTimeline.Fullscreen
        color: ColorTheme.colors.mobileTimeline.header.background

        width: timeline.width
        height: 23

        Text
        {
            id: currentDateLabel

            text: timeScale.labelFormatter.windowHeader(
                timeline.startTimeMs, timeline.endTimeMs, timeline.timeZone)

            color: ColorTheme.colors.mobileTimeline.header.text

            anchors.left: header.left
            anchors.leftMargin: 12
            anchors.verticalCenter: header.verticalCenter

            font.pixelSize: 12
            font.weight: 400
        }

        Rectangle
        {
            color: ColorTheme.colors.mobileTimeline.header.underline
            width: header.width
            height: 1
            anchors.bottom: header.bottom
        }

        Rectangle
        {
            color: ColorTheme.colors.mobileTimeline.header.shadow
            width: header.width
            height: 1
            anchors.top: header.bottom
        }
    }

    Item
    {
        id: content

        anchors.topMargin: timeline.mode === DataTimeline.Fullscreen ? 0 : header.height
        anchors.fill: timeline

        // Whether the window is scrolled in the scrubber mode, so the position follows it.
        // Measuring while dragged, so it doesn't drop for a moment when a drag turns into a fling.
        readonly property bool scrubbing: timeline.scrubberMode
            && (dragHandler.active || pinchHandler.active
                || kineticScroll.state !== KineticAnimation.Stopped)

        function cancelAnimations()
        {
            kineticScroll.stop()
            cancelWindowAnimations()
        }

        // Stops the animated scroll and zoom.
        function cancelWindowAnimations()
        {
            animatedScroll.stop()
            animatedScroll.toLive = false
            animatedZoom.stop()
        }

        // As `timeline.setWindowStart()`, but the animated scroll and zoom go on. In the scrubber
        // mode seeks by the shift of the window start instead, and stops the fling at the limits.
        function setWindowStart(newStartTimeMs)
        {
            if (timeline.scrubberMode)
            {
                // Not stopped from inside of its own position change.
                const unbounded = scrubTo(
                    timeline.positionMs + newStartTimeMs - timeScale.startTimeMs)
                if (!unbounded && kineticScroll.state === KineticAnimation.Running)
                    Qt.callLater(() => kineticScroll.stop())

                return unbounded
            }

            timeline.windowAtLive = newStartTimeMs + timeScale.durationMs >= NxGlobals.syncNowMs()

            timeScale.startTimeMs = MathUtils.bound(timeline.bottomBoundMs,
                newStartTimeMs, objects.topBoundMs - timeScale.durationMs)

            return timeScale.startTimeMs === Math.round(newStartTimeMs)
        }

        // In the scrubber mode, seeks to the specified time, as bounded by the scrubber; the
        // window follows. Returns true if the position is the specified time, false if it was
        // bounded.
        function scrubTo(timeMs)
        {
            const target = scrubber.seekTarget(timeMs)
            timeline.setPosition(target.atLive ? -1 : target.timeMs)
            return target.unbounded
        }

        // Scale with ticks and labels.
        TimeScale
        {
            id: timeScale

            width: chunkBarArea.width + timeline.timeScaleWidth
            clip: true

            startTimeMs: NxGlobals.syncNowMs() - durationMs
            durationMs: timeline.defaultDurationMs

            anchors.right: content.right
            height: content.height

            font.pixelSize: 12
            font.weight: 400

            textColor: mode === DataTimeline.Fullscreen
                ? ColorTheme.colors.mobileTimeline.fullscreen.scale.labels
                : ColorTheme.colors.mobileTimeline.scale.labels

            majorTickColor: mode === DataTimeline.Fullscreen
                ? ColorTheme.colors.mobileTimeline.fullscreen.scale.ticks
                : ColorTheme.colors.mobileTimeline.scale.ticks

            minorTickColor: mode === DataTimeline.Fullscreen
                ? ColorTheme.colors.mobileTimeline.fullscreen.scale.minorTicks
                : ColorTheme.colors.mobileTimeline.scale.minorTicks

            transitionTickColor: mode === DataTimeline.Fullscreen
                ? ColorTheme.colors.mobileTimeline.fullscreen.scale.transitionTicks
                : ColorTheme.colors.mobileTimeline.scale.transitionTicks

        }

        component AnimatedStripePattern: StripePattern
        {
            id: animatedStripePattern

            property bool active: true
            visible: active

            stripeWidth: 2
            gapWidth: 3

            verticalOffset: y + t * period

            readonly property real period:
            {
                const angle = angleDegrees * (Math.PI / 180)
                return (stripeWidth + gapWidth) / Math.cos(angle)
            }

            property real t: 0

            NumberAnimation on t
            {
                from: 0.0
                to: 1.0
                duration: 500
                loops: Animation.Infinite
                running: animatedStripePattern.active
            }
        }

        // Timeline Objects.
        Timeline.ObjectsList
        {
            id: objects

            anchors.left: content.left
            anchors.leftMargin: 12
            anchors.right: timeScale.left

            z: 1

            chunkProvider: timeline.chunkProvider
            minimumStackDurationMs: timeline.minimumDurationMs / (1.0 - zoomInMarginFraction * 2.0)

            startTimeMs: timeline.startTimeMs
            durationMs: timeline.durationMs
            liveTimeMs: NxGlobals.syncNowMs()
            currentPositionMs: timeline.positionMs

            bookmarksTextFilter: timeline.textFilter

            interactive: timeline.interactive

            // In the fullscreen mode the objects are still loaded for the chunk bar.
            headless: timeline.mode === DataTimeline.Fullscreen

            property real zoomInMarginFraction: 0.1

            function isZoomable(modelData)
            {
                return modelData.count > 1 && modelData.durationMs >= minimumStackDurationMs
            }

            function zoomToTile(modelData)
            {
                const marginMs = Math.round(modelData.durationMs * zoomInMarginFraction)

                timeline.setWindow(
                    modelData.positionMs - marginMs, modelData.durationMs + marginMs * 2)
            }

            onTapped: (modelData) =>
            {
                if (isZoomable(modelData))
                    zoomToTile(modelData)
                else
                    timeline.setPosition(modelData.positionMs)
            }

            onLongPressed: (modelData, tile) =>
            {
                if (isZoomable(modelData))
                    zoomToTile(modelData)
                else
                    timeline.detailsRequested(modelData, tile)
            }

            preloaderDelegate: Component
            {
                Item
                {
                    id: preloader

                    AnimatedStripePattern
                    {
                        id: stipple

                        // Reparent this item to a child of `eventChunks`.
                        parent: chunkPreloaders
                        width: chunkPreloaders.width

                        y: preloader.parent.parent.y
                        height: preloader.parent.parent.height

                        // Not the effective visibility of the preloader: the timeline may be
                        // hidden while another view shows its chunk preloaders.
                        visible: preloader.parent.opacity > 0.0

                        color: eventChunks.chunkColor
                        backgroundColor: recordingChunks.backgroundColor
                    }
                }
            }

            Connections
            {
                target: content

                function onHeightChanged()
                {
                    objects.beginBatchUpdate()
                    try
                    {
                        if (content.height <= 0)
                            return

                        // On the first height assignment, objects.height is 0, so
                        // objects.millisecondsPerPixel is meaninglessly large (durationMs / 1).
                        // Using it as a zoom reference would zoom out to weeks of data.
                        // Just set the initial height and skip the zoom calculation.
                        if (objects.height <= 0)
                        {
                            objects.height = content.height
                            return
                        }

                        // Zoom to keep approximately the same time-to-pixel ratio.
                        // Start time and duration are integer, thus we cannot ensure the same
                        // time-to-pixel ratio by zoom only.
                        const oldMillisecondsPerPixel = objects.millisecondsPerPixel
                        timeline.zoom(oldMillisecondsPerPixel / timeScale.millisecondsPerPixel)

                        // Desired height to ensure exactly the same time-to-pixel ratio.
                        const desiredHeight = timeScale.durationMs / oldMillisecondsPerPixel

                        // Do height adjustment only if it is sub-pixel.
                        if (Math.abs(desiredHeight - content.height) < 1)
                            objects.height = desiredHeight
                        else
                            objects.height = content.height
                    }
                    finally
                    {
                        objects.endBatchUpdate()
                    }
                }
            }
        }

        Timeline.Placeholder
        {
            id: contentPlaceholder

            anchors.fill: objects
            anchors.rightMargin: chunkBarArea.width

            active: !objects.headless && objects.hasContent === false
            objectsType: timeline.objectsType
        }

        // The place of the chunk bar, at the left edge of the time scale.
        Item
        {
            id: chunkBarArea

            width: 8
            height: content.height
            anchors.left: timeScale.left
        }

        // The chunk bar: archive chunks, under the event chunks.
        Timeline.ChunkBar
        {
            id: recordingChunks

            objectName: "recordingChunks"

            parent: timeline.chunkBarHost ?? chunkBarArea
            anchors.fill: parent
            mirrored: true //< Time goes upward.

            chunks: recordingChunkProvider.chunks
            startTimeMs: timeline.startTimeMs
            durationMs: timeline.durationMs

            backgroundColor: ColorTheme.colors.mobileTimeline.chunks.background
            chunkColor: ColorTheme.colors.mobileTimeline.chunks.recording

            // Motion or Objects chunks.
            Timeline.ChunkBar
            {
                id: eventChunks

                objectName: "eventChunks"

                anchors.fill: parent
                mirrored: true //< Time goes upward.

                chunks:
                {
                    switch (timeline.objectsType)
                    {
                        case Timeline.ObjectsLoader.ObjectsType.motion:
                            return motionChunkProvider.chunks

                        case Timeline.ObjectsLoader.ObjectsType.analytics:
                            return objectsChunkProvider.chunks

                        case Timeline.ObjectsLoader.ObjectsType.bookmarks:
                            return objects.bookmarkChunks
                    }

                    console.assert(false, `Unknown objectsType (${timeline.objectsType})`)
                    return []
                }

                startTimeMs: timeline.startTimeMs
                durationMs: timeline.durationMs

                backgroundColor: "transparent"

                chunkColor:
                {
                    switch (timeline.objectsType)
                    {
                        case Timeline.ObjectsLoader.ObjectsType.motion:
                            return ColorTheme.colors.mobileTimeline.chunks.motion

                        case Timeline.ObjectsLoader.ObjectsType.analytics:
                            return ColorTheme.colors.mobileTimeline.chunks.analytics

                        default:
                            return ColorTheme.colors.mobileTimeline.chunks.bookmarks
                    }
                }

                Item
                {
                    id: chunkPreloaders

                    anchors.fill: parent
                    clip: true

                    AnimatedStripePattern
                    {
                        id: initialLoadingIndicator

                        active: color.a > 0.0
                        anchors.fill: chunkPreloaders

                        backgroundColor: recordingChunks.backgroundColor

                        color:
                        {
                            if (objects.hasContent === false)
                                return "transparent"

                            if (timeline.chunkProvider.loading)
                                return ColorTheme.colors.mobileTimeline.chunks.lastSecond

                            if (timeline.objectsType === Timeline.ObjectsLoader.ObjectsType.motion
                                && timeline.chunkProvider.loadingMotion)
                            {
                                return ColorTheme.colors.mobileTimeline.chunks.motion
                            }

                            if (timeline.objectsType
                                    === Timeline.ObjectsLoader.ObjectsType.analytics
                                && timeline.chunkProvider.loadingAnalytics)
                            {
                                return ColorTheme.colors.mobileTimeline.chunks.analytics
                            }

                            return "transparent"
                        }
                    }

                    AnimatedStripePattern
                    {
                        id: lastSecondsIndicator

                        readonly property real kLastSecondsDurationMs: 3000

                        color: ColorTheme.colors.mobileTimeline.chunks.lastSecond
                        width: parent.width

                        active: !initialLoadingIndicator.active

                        // Update height each animation step when animated parameter t changes.
                        height: t, Math.max(0, timeScale.timeToPosition(
                            NxGlobals.syncNowMs() - kLastSecondsDurationMs))
                    }

                    // This container is further populated by reparenting preloader delegates from
                    // `objects` Timeline.ObjectsList.
                }
            }
        }

        TypedChunkProvider
        {
            id: recordingChunkProvider

            sourceProvider: timeline.chunkProvider
            contentType: ChunkProvider.RecordingContent
        }

        TypedChunkProvider
        {
            id: motionChunkProvider

            sourceProvider: timeline.chunkProvider
            contentType: ChunkProvider.MotionContent
            enabled: timeline.objectsType === Timeline.ObjectsLoader.ObjectsType.motion
        }

        TypedChunkProvider
        {
            id: objectsChunkProvider

            sourceProvider: timeline.chunkProvider
            contentType: ChunkProvider.AnalyticsContent
            enabled: timeline.objectsType === Timeline.ObjectsLoader.ObjectsType.analytics
        }

        Timeline.ScrubberController
        {
            id: scrubber

            positionMs: timeline.positionMs
            positionAtLive: timeline.positionAtLive
            durationMs: timeScale.durationMs
            millisecondsPerPixel: timeScale.millisecondsPerPixel
            location: timeline.scrubberLocation
            archiveStartMs: timeline.chunkProvider?.bottomBound ?? -1
            bottomBoundMs: timeline.bottomBoundMs
        }

        // In the scrubber mode the window follows the position.
        Connections
        {
            target: scrubber
            enabled: timeline.scrubberMode

            function onWindowStartMsChanged()
            {
                timeScale.startTimeMs = scrubber.windowStartMs
            }
        }

        Timeline.ScrubberMarker
        {
            y: timeScale.y + timeline.scrubberLocation * timeScale.height
            z: 1
            width: content.width
            height: 1

            visible: timeline.scrubberMode
        }

        // Scrolls the timeline when a time marker is dragged close to the edges.
        Timeline.EdgeScroller
        {
            timeScale: timeScale

            // Not while the marker is only pressed, e.g. held near an edge.
            active: timeMarkers.positioning && timeMarkers.dragging
            scenePosition: timeMarkers.dragScenePosition
            outset: timeline.mode === DataTimeline.Fullscreen ? 0 : 64
            inset: timeline.mode === DataTimeline.Fullscreen ? 64 : (timeMarkers.markerHeight / 2)

            onScrollRequested: (startTimeMs) =>
                content.setWindowStart(startTimeMs)
        }

        // Seeks new position when the timeline area is tapped outside of the time markers.
        TapHandler
        {
            id: tapHandler

            acceptedButtons: Qt.LeftButton

            // Time markers are delivered the press first, so this handler doesn't take presses on
            // them. Taps do nothing in the scrubber mode.
            enabled: timeline.interactive && !timeMarkers.pressed && !timeline.scrubberMode

            onTapped: (point) =>
            {
                content.cancelAnimations()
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
            enabled: timeline.interactive && !pinchHandler.active && !timeMarkers.pressed
            maximumPointCount: 1
            dragThreshold: 4
            target: null

            property bool draggingTimeline: false

            property real startTimeMs: 0

            function updatePosition(y)
            {
                if (kineticScroll.state === KineticAnimation.Running || draggingTimeline)
                {
                    content.setWindowStart(startTimeMs + (timeScale.millisecondsPerPixel
                        * (y - kineticScroll.startPosition.y)))
                }
            }

            onActiveChanged:
            {
                if (active)
                    startTimeMs = timeScale.startTimeMs

                if (draggingTimeline)
                {
                    if (active)
                        kineticScroll.startMeasurement(centroid.position)
                    else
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
                switch (transition)
                {
                    case PointerDevice.GrabPassive:
                    {
                        draggingTimeline = true
                        content.cancelAnimations()
                        break
                    }

                    case PointerDevice.UngrabPassive:
                    case PointerDevice.CancelGrabPassive:
                    {
                        draggingTimeline = false
                        break
                    }
                }
            }
        }

        KineticAnimation
        {
            id: kineticScroll

            onPositionChanged: (position) =>
                dragHandler.updatePosition(position.y)
        }

        // Zooms the timeline.
        PinchHandler
        {
            id: pinchHandler

            target: null
            enabled: timeline.interactive
            dragThreshold: 1

            onScaleChanged: (delta) =>
                timeline.zoom(1.0 / delta, timeScale.positionToTime(centroid.position.y))

            onTranslationChanged: (delta) =>
            {
                content.setWindowStart(timeScale.startTimeMs
                    + delta.y * timeScale.millisecondsPerPixel)
            }

            onActiveChanged:
            {
                if (active)
                    content.cancelAnimations()
            }
        }

        // Zooms the timeline.
        WheelHandler
        {
            id: wheelHandler

            onWheel: (wheel) =>
            {
                timeline.zoom(Math.pow(2.0, -wheel.angleDelta.y / 1200.0),
                    timeScale.positionToTime(wheel.y))
            }
        }

        NumberAnimation
        {
            id: animatedScroll

            duration: 250
            easing.type: Easing.OutCubic

            target: timeScale
            property: "startTimeMs"

            property bool toLive: false

            onFinished:
            {
                if (toLive)
                    timeline.windowAtLive = true
            }
        }

        NumberAnimation
        {
            id: animatedZoom

            duration: 250
            easing.type: Easing.OutCubic

            target: timeScale
            property: "durationMs"
        }
    }

    // Over the whole timeline, the header included, so the markers are inside of it.
    Timeline.TimeMarkersLayer
    {
        id: timeMarkers

        anchors.fill: timeline

        timeScale: timeScale
        visible: !timeline.scrubberMode

        positionMs: timeline.positionMs
        positionAtLive: timeline.positionAtLive
        windowAtLive: timeline.windowAtLive

        // Not while a gesture is already in progress on the timeline.
        interactive: timeline.interactive && !tapHandler.pressed && !dragHandler.active
            && !pinchHandler.active && !timeline.scrubberMode

        pullInEnabled: timeline.pullInEnabled
        pullInThreshold: timeline.pullInThreshold

        markerWidth: timeScale.width - chunkBarArea.width
        externalMarkerHeight: header.height

        preciseExternalMarker: timeline.mode !== DataTimeline.Fullscreen

        onPressedChanged:
        {
            if (timeMarkers.pressed)
                content.cancelAnimations()
        }

        onPositionRequested: (timeMs) =>
            timeline.setPosition(timeMs)

        onScrollRequested: (timeMs) =>
            timeline.scrollTo(timeMs)
    }

    Binding
    {
        target: timeline.chunkProvider
        property: "analyticsTextFilter"
        value: timeline.textFilter
        when: timeline.objectsType === Timeline.ObjectsLoader.ObjectsType.analytics
        restoreMode: Binding.RestoreNone
    }

    // When the archive data becomes available for each opened camera:
    // - adjusts bottom bound and current timeline window, if needed;
    // - adjusts the initial zoom level when the first camera is opened (if no archive exists
    //   within the default 24h window, zooms out to show the entire archive).
    Connections
    {
        target: timeline.chunkProvider

        property bool initialZoomApplied: false

        function onLoadingChanged()
        {
            if (timeline.chunkProvider.loading)
                return

            const nowMs = NxGlobals.syncNowMs()
            const archiveStartMs = timeline.chunkProvider.bottomBound

            // No archive at all.
            if (archiveStartMs < 0)
                return

            d.bottomBoundMs = Math.min(nowMs - timeline.defaultDurationMs, archiveStartMs)

            if (initialZoomApplied)
            {
                if (timeline.scrubberMode || timeScale.startTimeMs >= d.bottomBoundMs)
                    return //< In the scrubber mode the window follows the position.

                timeScale.startTimeMs = d.bottomBoundMs
                timeScale.durationMs = Math.min(timeScale.durationMs, nowMs - d.bottomBoundMs)
                timeline.windowAtLive = timeScale.startTimeMs + timeScale.durationMs >= nowMs
                return
            }

            initialZoomApplied = true

            // Check if the latest archive chunk extends into the last 24 hours.
            const latestChunkEndMs =
                timeline.chunkProvider.closestChunkEndMs(nowMs, /*forward*/ false)
            if (latestChunkEndMs >= 0 && latestChunkEndMs >= nowMs - timeline.defaultDurationMs)
                return //< There is archive within the default window; keep the 24h zoom.

            // No archive within the last 24 hours. Zoom out to show the entire archive.
            const archiveDurationMs = nowMs - archiveStartMs
            if (archiveDurationMs > timeline.defaultDurationMs)
            {
                timeScale.durationMs = archiveDurationMs
                if (timeline.scrubberMode)
                    return //< The window follows the position.

                timeScale.startTimeMs = archiveStartMs
                timeline.windowAtLive = true
            }
        }
    }

    Connections
    {
        id: d

        property real bottomBoundMs: NxGlobals.syncNowMs() - timeline.defaultDurationMs

        target: timeline.Window.window

        function onAfterAnimating()
        {
            const nowMs = NxGlobals.syncNowMs()
            objects.liveTimeMs = nowMs

            if (timeline.positionAtLive)
                timeline.positionMs = nowMs

            if (timeline.windowAtLive)
            {
                timeScale.startTimeMs = MathUtils.bound(
                    nowMs - timeScale.durationMs,
                    timeScale.startTimeMs,
                    objects.topBoundMs - timeScale.durationMs)
            }
        }
    }
}
