// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Core
import Nx.Test

import nx.vms.client.core

TestCase
{
    id: test

    name: "Nx.Screens.VideoScreen.HorizontalTimelineProxy"

    // Required for the mouse events, since they reach only a visible item of the shown window.
    when: windowShown
    visible: true
    width: 400
    height: 400

    readonly property real kMinuteMs: 60 * 1000
    readonly property real kHourMs: 60 * kMinuteMs

    readonly property real kProxyWidth: 360

    // The directory of the components has no qmldir, so they are loaded by URL, relative to
    // VideoScreen, which the module resolves: from the resources or from QML_IMPORT_PATH.
    readonly property string videoScreenUrl:
        Qt.createComponent("Nx.Screens", "VideoScreen").url.toString()
    readonly property url timelineUrl:
        new URL("private/VideoScreen/DataTimeline.qml", videoScreenUrl).toString()
    readonly property url proxyUrl:
        new URL("private/VideoScreen/HorizontalTimelineProxy.qml", videoScreenUrl).toString()

    property Item timeline
    property Item proxy

    // Recorded by the `given` functions.
    property real initialPositionMs: 0
    property real initialStartTimeMs: 0
    property real initialDurationMs: 0
    property real initialEndTimeMs: 0

    property point dragPoint

    ChunkProvider
    {
        id: chunkProvider
    }

    function init()
    {
        failOnWarning(/.?/)
    }

    // The temporary objects are destroyed in the order of creation: the proxy is destroyed first,
    // so it doesn't outlive the timeline it requires.
    function cleanup()
    {
        proxy?.destroy()
    }

    function test_showsTimelineWindow()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        thenProxyShowsTimelineWindow()
    }

    function test_dragLeftShowsLaterTimes()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        givenPositionSet(initialStartTimeMs + 50 * kMinuteMs)
        whenDragged(-100)
        thenWindowStartLater()
        thenPosition(initialPositionMs)
        thenProxyShowsTimelineWindow()
    }

    function test_dragRightShowsEarlierTimes()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        givenPositionSet(initialEndTimeMs - 10 * kMinuteMs)
        whenDragged(100)
        thenWindowStartEarlier()
        thenWindowNotAtLive()
        thenPosition(initialPositionMs)
    }

    function test_dragIsBoundedByLive()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        whenDragged(-5000)
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_gestureActiveWhileDragging()
    {
        givenProxy()
        whenDragStarted(50)
        thenGestureActive(true)
        whenDragFinished()
        thenGestureActive(false)
    }

    function test_tapSeeksToTappedTime()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        whenTappedAt(initialEndTimeMs - 30 * kMinuteMs)
        thenPositionAbout(initialEndTimeMs - 30 * kMinuteMs)
    }

    // The pinch scale counts from its activation, after the fingers have moved a bit.
    function test_pinchApartZoomsIn()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        whenPinched(2)
        thenDurationShorter()
    }

    function test_wheelZoomsTimeline()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        whenWheeled(120)
        thenDuration(Math.round(kHourMs * Math.pow(2, -0.1)))
    }

    function test_draggingMarkerSetsPosition()
    {
        givenProxy()
        givenZoomedTo(kHourMs)
        givenPositionSet(initialEndTimeMs - 30 * kMinuteMs)
        whenMarkerDragStarted(-50)
        thenPositioning(true)
        whenDragFinished()
        thenPositioning(false)
        thenPositionEarlierByPixels(50)
    }

    // Scrubber mode.

    function test_scrubberDragLeftSeeksLater()
    {
        givenProxy()
        givenPositionSet(initialEndTimeMs - 6 * kHourMs)
        givenScrubberMode()
        whenDragged(-100)
        thenPositionLater()
        thenPositionAtScrubber()
    }

    function test_scrubberPositioningWhileScrolling()
    {
        givenProxy()
        givenPositionSet(initialEndTimeMs - 6 * kHourMs)
        givenScrubberMode()
        whenDragStarted(-50)
        thenPositioning(true)
        whenDragFinished()
        thenPositioning(false)
    }

    function test_scrubberScrollStopsAtLive()
    {
        givenProxy()
        givenPositionSet(initialEndTimeMs - 6 * kHourMs)
        givenScrubberMode()
        whenDragged(-5000)
        thenPositionAtLive()
        thenPositionAtScrubberEventually()
    }

    function test_scrubberFlingStopsAtLimit()
    {
        givenProxy()
        givenPositionSet(initialEndTimeMs - kHourMs)
        givenScrubberMode()
        whenFlung(-3000)
        thenPositionAtLive()
        thenPositioning(false, 500)
    }

    function test_scrubberPinchDoesNotSeek()
    {
        givenProxy()
        givenPositionSet(initialEndTimeMs - 6 * kHourMs)
        givenScrubberMode()
        whenPinched(2)
        thenPosition(initialPositionMs)
        thenPositionAtScrubber()
    }

    function test_scrubberTapDoesNothing()
    {
        givenProxy()
        givenPositionSet(initialEndTimeMs - 6 * kHourMs)
        givenScrubberMode()
        whenTappedAt(initialStartTimeMs + kHourMs)
        thenPosition(initialPositionMs)
    }

    // Given.

    // The proxy shows the timeline, which is hidden and as tall as the proxy is wide, as in the
    // fullscreen controls.
    function givenProxy()
    {
        const timelineComponent = Qt.createComponent(timelineUrl)
        compare(timelineComponent.status, Component.Ready)

        timeline = createTemporaryObject(timelineComponent, test, {
            width: 100,
            height: kProxyWidth,
            visible: false,
            mode: 1, //< DataTimeline.Fullscreen
            chunkProvider: chunkProvider})

        verify(!!timeline, "Component exists")

        const proxyComponent = Qt.createComponent(proxyUrl)
        compare(proxyComponent.status, Component.Ready)

        proxy = createTemporaryObject(proxyComponent, test,
            {x: 20, y: 200, width: kProxyWidth, timeline: timeline})

        verify(!!proxy, "Component exists")

        // As in the application, where the timeline is shown before anything changes it.
        waitForRendering(proxy)
        recordInitialState()
    }

    // In steps, since too small zoom factors are ignored.
    function givenZoomedTo(durationMs)
    {
        let steps = 100
        while (timeline.durationMs > durationMs + 1 && steps-- > 0)
            timeline.zoom(Math.max(durationMs / timeline.durationMs, 0.01))

        recordInitialState()
    }

    function givenWindowStart(timeMs)
    {
        timeline.setWindowStart(timeMs)
        recordInitialState()
    }

    function givenPositionSet(timeMs)
    {
        timeline.setPosition(timeMs)
        recordInitialState()
    }

    function givenScrubberMode()
    {
        timeline.scrubberMode = true
        recordInitialState()
    }

    // When.

    // Left (negative `dx`) is to later times. Starts left of the middle, away from the marker
    // of a position near the latest end.
    function whenDragStarted(dx)
    {
        startDrag(Qt.point(150, proxy.height / 2), dx, /*stepDelayMs*/ 50)
    }

    // Without a fling.
    function whenDragFinished()
    {
        mouseRelease(proxy, dragPoint.x, dragPoint.y, Qt.LeftButton, Qt.NoModifier, 300)
    }

    function whenDragged(dx)
    {
        whenDragStarted(dx)
        whenDragFinished()
    }

    function whenMarkerDragStarted(dx)
    {
        startDrag(scalePointAt(timeline.positionMs), dx, /*stepDelayMs*/ 50)
    }

    // Away from the marker, at the top of the proxy.
    function whenTappedAt(timeMs)
    {
        mouseClick(proxy, scalePointAt(timeMs).x, 1)
    }

    function whenWheeled(delta)
    {
        mouseWheel(proxy, kProxyWidth / 2, proxy.height / 2, 0, delta)
    }

    // Horizontally, centered 100 pixels left of the middle.
    function whenPinched(scale)
    {
        const centerX = kProxyWidth / 2 - 100
        const centerY = proxy.height / 2
        const initialDistance = 30
        const steps = 5

        const sequence = touchEvent(proxy)
        sequence.press(0, proxy, centerX - initialDistance, centerY)
            .press(1, proxy, centerX + initialDistance, centerY)
            .commit()

        for (let i = 1; i <= steps; ++i)
        {
            const distance = initialDistance * (1 + (scale - 1) * i / steps)
            sequence.move(0, proxy, centerX - distance, centerY)
                .move(1, proxy, centerX + distance, centerY)
                .commit()
        }

        const finalDistance = initialDistance * scale
        sequence.release(0, proxy, centerX - finalDistance, centerY)
            .release(1, proxy, centerX + finalDistance, centerY)
            .commit()
    }

    function whenFlung(dx)
    {
        startDrag(Qt.point(150, proxy.height / 2), dx, /*stepDelayMs*/ 10)
        mouseRelease(proxy, dragPoint.x, dragPoint.y)
    }

    // Then.

    function thenProxyShowsTimelineWindow()
    {
        compare(proxy.startTimeMs, timeline.startTimeMs)
        compare(proxy.durationMs, timeline.durationMs)
    }

    function thenWindowStartLater()
    {
        tryVerify(() => timeline.startTimeMs > initialStartTimeMs)
    }

    function thenWindowStartEarlier()
    {
        tryVerify(() => timeline.startTimeMs < initialStartTimeMs)
    }

    function thenWindowAtLive()
    {
        tryCompare(timeline, "windowAtLive", true)
    }

    function thenWindowNotAtLive()
    {
        tryCompare(timeline, "windowAtLive", false)
    }

    function thenWindowEndsAtLive()
    {
        tryVerify(() => Math.abs(timeline.endTimeMs - NxGlobals.syncNowMs()) <= 100)
    }

    function thenDuration(durationMs)
    {
        tryCompare(timeline, "durationMs", durationMs)
    }

    function thenDurationShorter()
    {
        tryVerify(() => timeline.durationMs < initialDurationMs)
    }

    function thenPosition(timeMs)
    {
        tryCompare(timeline, "positionMs", timeMs)
    }

    // Within a pixel.
    function thenPositionAbout(timeMs)
    {
        tryVerify(() => Math.abs(timeline.positionMs - timeMs) <= pixelMs())
    }

    // Within two pixels.
    function thenPositionEarlierByPixels(pixels)
    {
        const expectedMs = initialPositionMs - pixels * pixelMs()
        tryVerify(() => Math.abs(timeline.positionMs - expectedMs) <= 2 * pixelMs())
    }

    function thenPositioning(expected, timeoutMs = 5000)
    {
        tryCompare(timeline, "positioning", expected, timeoutMs)
    }

    function thenGestureActive(expected)
    {
        tryCompare(proxy, "gestureActive", expected)
    }

    function thenPositionLater()
    {
        tryVerify(() => timeline.positionMs > initialPositionMs)
    }

    function thenPositionAtLive()
    {
        tryCompare(timeline, "positionAtLive", true)
    }

    // At `scrubberLocation` of the window from its latest end.
    function thenPositionAtScrubber()
    {
        verify(Math.abs(scrubberOffset() - timeline.scrubberLocation) <= 0.001)
    }

    function thenPositionAtScrubberEventually()
    {
        tryVerify(() => Math.abs(scrubberOffset() - timeline.scrubberLocation) <= 0.001)
    }

    // Helpers.

    function recordInitialState()
    {
        initialPositionMs = timeline.positionMs
        initialStartTimeMs = timeline.startTimeMs
        initialDurationMs = timeline.durationMs
        initialEndTimeMs = timeline.endTimeMs
    }

    function timeScaleItem()
    {
        const timeScale = TestUtils.findById(proxy, "timeScale")
        verify(!!timeScale, "Object exists")
        return timeScale
    }

    // Milliseconds per pixel of the proxy time scale, for the tolerances.
    function pixelMs()
    {
        return timeScaleItem().millisecondsPerPixel
    }

    // The point of the time on the proxy time scale, in the proxy coordinates.
    function scalePointAt(timeMs)
    {
        const timeScale = timeScaleItem()
        return timeScale.mapToItem(proxy, timeScale.timeToPosition(timeMs), timeScale.height / 2)
    }

    // From the window end to the position, as a fraction of the window.
    function scrubberOffset()
    {
        return (timeline.endTimeMs - timeline.positionMs) / timeline.durationMs
    }

    function startDrag(point, dx, stepDelayMs)
    {
        const steps = 5
        mousePress(proxy, point.x, point.y)

        for (let i = 1; i <= steps; ++i)
            mouseMove(proxy, point.x + dx * i / steps, point.y, stepDelayMs, Qt.LeftButton)

        dragPoint = Qt.point(point.x + dx, point.y)
    }
}
