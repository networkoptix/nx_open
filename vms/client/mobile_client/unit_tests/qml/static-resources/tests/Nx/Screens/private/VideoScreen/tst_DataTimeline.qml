// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Core
import Nx.Test

import nx.vms.client.core

TestCase
{
    id: test

    name: "Nx.Screens.VideoScreen.DataTimeline"

    // Required for the mouse events, since they reach only a visible item of the shown window.
    when: windowShown
    visible: true
    width: 400
    height: 400

    readonly property real kSecondMs: 1000
    readonly property real kMinuteMs: 60 * kSecondMs
    readonly property real kHourMs: 60 * kMinuteMs

    // The directory of DataTimeline has no qmldir, so the component is loaded by URL, relative to
    // VideoScreen, which the module resolves: from the resources or from QML_IMPORT_PATH.
    readonly property url timelineUrl: new URL("private/VideoScreen/DataTimeline.qml",
        Qt.createComponent("Nx.Screens", "VideoScreen").url.toString()).toString()

    property Item timeline

    // Recorded by the `given` functions.
    property real initialPositionMs: 0
    property real initialStartTimeMs: 0
    property real initialDurationMs: 0
    property real initialEndTimeMs: 0

    property point dragPoint

    ChunkProviderMock
    {
        id: chunkProvider
    }

    function init()
    {
        failOnWarning(/.?/)
        chunkProvider.archiveStartMs = -1
    }

    // Window and position.

    function test_initialWindowIsAtLive()
    {
        givenTimeline()
        thenWindowAtLive()
        thenWindowEndsAtLive()
        thenPositionAtLive()
    }

    function test_windowAtLiveFollowsLive()
    {
        givenTimeline()
        whenWaited(300)
        thenWindowEndLaterBy(200)
        thenWindowEndsAtLive()
    }

    function test_positionInsideWindowKeepsWindow()
    {
        givenTimeline()
        whenPositionSet(initialEndTimeMs - 6 * kHourMs)
        thenPosition(initialEndTimeMs - 6 * kHourMs)
        thenPositionNotAtLive()
        thenWindowAtLive()
    }

    function test_positionInFutureIsLive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenPositionSet(NxGlobals.syncNowMs() + kHourMs)
        thenPositionAtLive()
        thenPositionNearNow()
    }

    // As the player plays it.
    function test_positionIsInWholeMilliseconds()
    {
        givenTimeline()
        whenPositionSet(initialEndTimeMs - 30 * kMinuteMs + 0.6)
        thenPosition(initialEndTimeMs - 30 * kMinuteMs + 1)
    }

    function test_positionMinusOneIsLive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenPositionSet(-1)
        thenPositionAtLive()
        thenPositionNearNow()
    }

    function test_positionOutsideWindowScrollsItToCenter()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        whenPositionSet(initialEndTimeMs - 6 * kHourMs)
        thenWindowCenteredAt(initialEndTimeMs - 6 * kHourMs)
        thenWindowNotAtLive()
    }

    function test_scrollToCentersWindow()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        whenScrolledTo(initialEndTimeMs - 3 * kHourMs)
        thenWindowCenteredAt(initialEndTimeMs - 3 * kHourMs)
        thenDuration(kHourMs)
    }

    function test_scrollToMinusOneMovesWindowToLive()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        whenScrolledTo(-1)
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_positionAtLiveScrollsWindowToLive()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        whenPositionSet(-1)
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    // The position is at live, so the marker above the window displays Live.
    function test_tapOnLiveMarkerScrollsWindowToLive()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        whenExternalMarkerTapped()
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_setWindowAnimatesToWindow()
    {
        givenTimeline()
        whenWindowSet(initialEndTimeMs - 10 * kHourMs, 2 * kHourMs)
        thenWindowEventually(initialEndTimeMs - 10 * kHourMs, 2 * kHourMs)
        thenWindowNotAtLive()
    }

    function test_setWindowIsBoundedByBottomBound()
    {
        givenTimeline()
        whenWindowSet(timeline.bottomBoundMs - kHourMs, 2 * kHourMs)
        thenWindowEventually(timeline.bottomBoundMs, 2 * kHourMs)
    }

    // The window is shortened to end at live, so its duration is up to the time of the call, and
    // then it follows live.
    function test_setWindowReachingLiveEndsAtLive()
    {
        givenTimeline()
        whenWindowSet(NxGlobals.syncNowMs() - kHourMs, 2 * kHourMs)
        thenDurationAbout(kHourMs)
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_windowStartIsBoundedByLive()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        whenWindowStartSet(NxGlobals.syncNowMs())
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_windowStartIsBoundedByBottomBound()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        whenWindowStartSet(timeline.bottomBoundMs - 5 * kHourMs)
        thenWindowStart(timeline.bottomBoundMs)
        thenWindowNotAtLive()
    }

    function test_followPositionShiftsWindowToLaterPosition()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        givenPositionMovedTo(initialEndTimeMs + 2 * kHourMs)
        whenPositionFollowed()
        thenWindowEnd(initialPositionMs + 1)
    }

    function test_followPositionShiftsWindowToEarlierPosition()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        givenPositionMovedTo(initialStartTimeMs - 2 * kHourMs)
        whenPositionFollowed()
        thenWindowStart(initialPositionMs)
    }

    function test_followPositionAtLiveMovesWindowToLive()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        givenPositionMovedToLive()
        whenPositionFollowed()
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_containsTimesInWindow()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        thenContains(initialStartTimeMs + 30 * kMinuteMs, true)
        thenContains(initialStartTimeMs - 1, false)
        thenContains(initialStartTimeMs + kHourMs + 1, false)
    }

    function test_windowAtLiveContainsFuture()
    {
        givenTimeline()
        thenContains(NxGlobals.syncNowMs() + kHourMs, true)
    }

    // Zoom.

    function test_zoomKeepsPositionInPlace()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenZoomed(0.5)
        thenDuration(12 * kHourMs)
        thenPositionAtSameFraction()
        thenWindowNotAtLive()
    }

    function test_zoomAtLiveKeepsWindowAtLive()
    {
        givenTimeline()
        whenZoomed(0.5)
        thenDuration(12 * kHourMs)
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_zoomKeepsPivotInPlace()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenZoomedAround(0.5, initialEndTimeMs - 18 * kHourMs)
        thenTimeAtSameFraction(initialEndTimeMs - 18 * kHourMs)
    }

    function test_zoomIsBoundedByMinimumDuration()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenZoomedTo(1)
        thenDuration(timeline.minimumDurationMs)
    }

    function test_zoomIsBoundedByBottomBound()
    {
        givenTimeline()
        whenZoomed(4)
        thenDurationAtMost(NxGlobals.syncNowMs() - timeline.bottomBoundMs)
        thenWindowStartAtLeast(timeline.bottomBoundMs)
    }

    // The pinch scale counts from its activation, after the fingers have moved a bit.
    function test_pinchApartZoomsIn()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        whenPinched(2)
        thenDurationShorter()
    }

    function test_wheelZoomsTimeline()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        whenWheeled(120)
        thenDuration(Math.round(kHourMs * Math.pow(2, -0.1)))
    }

    function test_resizeKeepsScale()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        whenResized(300)
        thenDurationAbout(kHourMs * (300 - 23) / (400 - 23)) //< Without the header.
        thenWindowAtLive()
    }

    // Scrolling.

    function test_dragUpShowsEarlierTimes()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenDragged(-100)
        thenWindowStartEarlier()
        thenWindowNotAtLive()
        thenPosition(initialPositionMs)
    }

    function test_dragIsBoundedByBottomBound()
    {
        givenTimeline()
        givenZoomedTo(6 * kHourMs)
        whenDragged(-5000)
        thenWindowStart(timeline.bottomBoundMs)
    }

    function test_dragBackToLiveReturnsWindowToLive()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenDragged(-100)
        whenDragged(500)
        thenWindowAtLive()
        thenWindowEndsAtLive()
    }

    function test_gestureActiveWhileDragging()
    {
        givenTimeline()
        whenDragStarted(-50)
        thenGestureActive(true)
        whenDragFinished()
        thenGestureActive(false)
    }

    // Taps.

    function test_tapSeeksToTappedTime()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        whenTappedAt(initialEndTimeMs - 30 * kMinuteMs)
        thenPositionAbout(initialEndTimeMs - 30 * kMinuteMs)
        thenPositionNotAtLive()
    }

    function test_tapAtTopOfWindowAtLiveSeeksToLive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenTappedAtTop()
        thenPositionAtLive()
    }

    // Header.

    function test_dragOnHeaderDoesNotScroll()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        whenDraggedOnHeader(100)
        thenWindowStart(initialStartTimeMs)
    }

    function test_pinchOnHeaderDoesNotZoom()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenWindowStart(initialEndTimeMs - 5 * kHourMs)
        whenPinchedOnHeader(2)
        thenDuration(initialDurationMs)
        thenWindowStart(initialStartTimeMs)
    }

    function test_tapOnHeaderDoesNotSeek()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenPositionBeforeEnd(30 * kMinuteMs)
        whenHeaderTapped()
        thenPosition(initialPositionMs)
    }

    // Time markers.

    function test_draggingMarkerSetsPosition()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenMarkerDragged(50)
        thenPositionEarlierByPixels(50)
        thenPositioning(false)
    }

    function test_positioningWhileDraggingMarker()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenMarkerDragStarted(50)
        thenPositioning(true)
        whenDragFinished()
        thenPositioning(false)
    }

    function test_tapOnExternalMarkerScrollsToPosition()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenPositionMovedTo(initialEndTimeMs - 6 * kHourMs)
        whenExternalMarkerTapped()
        thenWindowCenteredAt(initialEndTimeMs - 6 * kHourMs)
    }

    // The Live marker of the window at live is over the header. It is draggable also after a tap
    // on the header while the position was inside of the window.
    function test_liveMarkerDragAfterTapOnHeaderSetsPosition()
    {
        givenTimeline()
        givenZoomedTo(kHourMs)
        givenPositionBeforeEnd(30 * kMinuteMs)
        givenHeaderTapped()
        givenPositionMovedToLive()
        whenExternalMarkerDragged(50)
        thenPositionNotAtLive()
    }

    function test_externalPositioningIsPositioning()
    {
        givenTimeline()
        whenPositionedExternally()
        thenPositioning(true)
    }

    // Scrubber mode.

    function test_scrubberModePutsPositionAtScrubber()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        whenScrubberModeSet(true)
        thenPosition(initialPositionMs)
        thenPositionAtScrubber()
    }

    function test_scrubberLocationIsFractionFromTop()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberLocation(0.25)
        whenScrubberModeSet(true)
        thenPositionAtScrubber()
    }

    function test_scrubberWindowFollowsPosition()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenPositionChanged(10 * kMinuteMs)
        thenPositionAtScrubber()
    }

    function test_scrubberWindowFollowsJumpInstantly()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenPositionSet(initialPositionMs - 3 * kHourMs)
        thenPosition(initialPositionMs - 3 * kHourMs)
        thenPositionAtScrubber()
    }

    function test_scrubberWindowFollowsLive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenPositionMovedToLive()
        thenPositionAtLive()
        thenPositionAtScrubberEventually()
    }

    function test_scrubberDragDownSeeksLater()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenDragged(100)
        thenPositionLater()
        thenPositionAtScrubber()
    }

    // A drag computes the time from pixels.
    function test_scrubberPositionIsInWholeMilliseconds()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenDragged(100)
        thenPositionInWholeMilliseconds()
    }

    function test_scrubberPositioningWhileScrolling()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenDragStarted(50)
        thenPositioning(true)
        whenDragFinished()
        thenPositioning(false)
    }

    function test_scrubberScrollStopsAtLive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenDragged(5000)
        thenPositionAtLive()
        thenPositionAtScrubberEventually()
    }

    // The archive is shorter than the default window, so it starts later than the bottom bound.
    function test_scrubberScrollStopsAtArchiveStart()
    {
        givenTimeline()
        const archiveStartMs = initialEndTimeMs - 12 * kHourMs
        givenArchiveStart(archiveStartMs)
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenDragged(-5000)
        thenPosition(archiveStartMs)
        thenPositionAtScrubber()
    }

    function test_scrubberScrollStopsAtBottomBoundWithoutArchive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenDragged(-5000)
        thenPositionAtBottomBound()
        thenPositionAtScrubber()
    }

    function test_scrubberFlingStopsAtLimit()
    {
        givenTimeline()
        givenPositionBeforeEnd(kHourMs)
        givenScrubberMode()
        whenFlung(3000)
        thenPositionAtLive()
        thenPositioning(false, 500)
    }

    function test_scrubberZoomDoesNotSeek()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenZoomed(0.5)
        thenPosition(initialPositionMs)
        thenPositionAtScrubber()
    }

    // With an odd duration a position in whole milliseconds, as played, is half a millisecond off
    // a whole window start.
    function test_scrubberZoomWithOddDurationDoesNotSeek()
    {
        givenTimeline()
        givenScrubberMode()
        givenWindowDuration(kHourMs + 1) //< Odd duration.
        givenPositionMovedTo(initialEndTimeMs - 6 * kHourMs)
        whenZoomed(0.5)
        thenPosition(initialPositionMs)
        thenPositionAtScrubber()
    }

    // With an odd duration a position in whole milliseconds, as played, is half a millisecond off
    // a whole window start.
    function test_scrubberZeroScrollDoesNotSeek()
    {
        givenTimeline()
        givenScrubberMode()
        givenWindowDuration(kHourMs + 1) //< Odd duration.
        givenPositionMovedTo(initialEndTimeMs - 6 * kHourMs)
        whenWindowStartSet(timeline.startTimeMs)
        thenPosition(initialPositionMs)
    }

    function test_scrubberPinchAtLiveStaysAtLive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        givenZoomedTo(10 * kSecondMs)
        givenScrubberAtLive()
        whenPinched(2, /*stepDelayMs*/ 50)
        thenPositionAtLive()
    }

    function test_scrubberTapDoesNothing()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenTappedAt(initialStartTimeMs + kHourMs)
        thenPosition(initialPositionMs)
        thenPositionAtScrubber()
    }

    function test_scrubberResizeKeepsPositionAtScrubber()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        givenZoomedTo(12 * kHourMs)
        whenResized(300)
        thenPosition(initialPositionMs)
        thenPositionAtScrubber()
    }

    function test_scrubberCalendarSeeksToTimeAtScrubber()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        whenWindowSet(initialStartTimeMs + 2 * kHourMs, 6 * kHourMs)
        thenDuration(6 * kHourMs)
        thenPosition(initialStartTimeMs + 2 * kHourMs + 6 * kHourMs * 0.5)
        thenPositionAtScrubber()
    }

    function test_leavingScrubberModeReturnsWindowBelowLive()
    {
        givenTimeline()
        givenPositionBeforeEnd(6 * kHourMs)
        givenScrubberMode()
        givenScrubberAtLive()
        whenScrubberModeSet(false)
        thenWindowNotBeyondLive()
        thenWindowAtLive()
    }

    // Given.

    function givenTimeline()
    {
        const component = Qt.createComponent(timelineUrl)
        compare(component.status, Component.Ready)

        timeline = createTemporaryObject(component, test,
            {width: 200, height: 400, chunkProvider: chunkProvider})

        verify(!!timeline, "Component exists")

        // As in the application, where the timeline is shown before anything changes it.
        waitForRendering(timeline)
        recordInitialState()
    }

    function givenPositionBeforeEnd(offsetMs)
    {
        timeline.setPosition(timeline.endTimeMs - offsetMs)
        recordInitialState()
    }

    // In steps, since too small zoom factors are ignored.
    function givenZoomedTo(durationMs)
    {
        whenZoomedTo(durationMs)
        recordInitialState()
    }

    function givenWindowStart(timeMs)
    {
        timeline.setWindowStart(timeMs)
        recordInitialState()
    }

    // As the timeline controller follows the playback, without scrolling.
    function givenPositionMovedTo(timeMs)
    {
        timeline.positionAtLive = false
        timeline.positionMs = timeMs
        recordInitialState()
    }

    // As the timeline controller switches to live.
    function givenPositionMovedToLive()
    {
        timeline.positionAtLive = true
    }

    function givenDragged(dy)
    {
        whenDragged(dy)
        recordInitialState()
    }

    function givenHeaderTapped()
    {
        whenHeaderTapped()
    }

    function givenScrubberLocation(location)
    {
        timeline.scrubberLocation = location
    }

    // Being recorded since then.
    function givenArchiveStart(timeMs)
    {
        chunkProvider.archiveStartMs = timeMs
    }

    function givenScrubberMode()
    {
        timeline.scrubberMode = true
        recordInitialState()
    }

    // In the scrubber mode the window also seeks to the time at the scrubber.
    function givenWindowDuration(durationMs)
    {
        timeline.setWindow(timeline.startTimeMs, durationMs)
        recordInitialState()
    }

    // As the timeline controller switches to live; waits until the window follows it, above live.
    function givenScrubberAtLive()
    {
        whenPositionMovedToLive()
        tryVerify(() => timeline.endTimeMs > NxGlobals.syncNowMs())
    }

    // When.

    function whenWaited(ms)
    {
        wait(ms)
    }

    function whenPositionSet(timeMs)
    {
        timeline.setPosition(timeMs)
    }

    function whenScrolledTo(timeMs)
    {
        timeline.scrollTo(timeMs)
    }

    function whenWindowSet(startTimeMs, durationMs)
    {
        timeline.setWindow(startTimeMs, durationMs)
    }

    function whenWindowStartSet(timeMs)
    {
        timeline.setWindowStart(timeMs)
    }

    function whenPositionFollowed()
    {
        timeline.followPosition()
    }

    function whenZoomed(factor)
    {
        timeline.zoom(factor)
    }

    function whenZoomedAround(factor, pivotMs)
    {
        timeline.zoom(factor, pivotMs)
    }

    // In steps, since too small zoom factors are ignored.
    function whenZoomedTo(durationMs)
    {
        let steps = 100
        while (timeline.durationMs > durationMs + 1 && steps-- > 0)
            timeline.zoom(Math.max(durationMs / timeline.durationMs, 0.01))
    }

    function whenResized(height)
    {
        timeline.height = height
    }

    function whenWheeled(delta)
    {
        mouseWheel(timeline, 50, 200, 0, delta)
    }

    // Vertically, centered at (50, 250).
    function whenPinched(scale, stepDelayMs = 0)
    {
        const centerX = 50
        const centerY = 250
        const initialDistance = 30
        const steps = 5

        const sequence = touchEvent(timeline)
        sequence.press(0, timeline, centerX, centerY - initialDistance)
            .press(1, timeline, centerX, centerY + initialDistance)
            .commit()

        for (let i = 1; i <= steps; ++i)
        {
            wait(stepDelayMs)

            const distance = initialDistance * (1 + (scale - 1) * i / steps)
            sequence.move(0, timeline, centerX, centerY - distance)
                .move(1, timeline, centerX, centerY + distance)
                .commit()
        }

        const finalDistance = initialDistance * scale
        sequence.release(0, timeline, centerX, centerY - finalDistance)
            .release(1, timeline, centerX, centerY + finalDistance)
            .commit()
    }

    // Down is to later times. Starts away from the markers.
    function whenDragStarted(dy)
    {
        startDrag(Qt.point(50, 200), dy, /*stepDelayMs*/ 50)
    }

    // Without a fling.
    function whenDragFinished()
    {
        mouseRelease(timeline, dragPoint.x, dragPoint.y, Qt.LeftButton, Qt.NoModifier, 300)
    }

    function whenDragged(dy)
    {
        whenDragStarted(dy)
        whenDragFinished()
    }

    function whenMarkerDragStarted(dy)
    {
        startDrag(scalePointAt(timeline.positionMs), dy, /*stepDelayMs*/ 50)
    }

    function whenMarkerDragged(dy)
    {
        whenMarkerDragStarted(dy)
        whenDragFinished()
    }

    // Away from the markers, in the objects area.
    function whenTappedAt(timeMs)
    {
        const point = scalePointAt(timeMs)
        mouseClick(timeline, 50, point.y)
    }

    // At the top edge of the time scale.
    function whenTappedAtTop()
    {
        mouseClick(timeline, 50, timeScaleItem().mapToItem(timeline, 0, 0).y)
    }

    function whenExternalMarkerTapped()
    {
        const marker = TestUtils.findById(timeline, "externalTimeMarker")
        verify(!!marker, "Object exists")
        mouseClick(marker)
    }

    function whenExternalMarkerDragged(dy)
    {
        const marker = TestUtils.findById(timeline, "externalTimeMarker")
        verify(!!marker, "Object exists")
        startDrag(marker.mapToItem(timeline, marker.width / 2, marker.height / 2), dy,
            /*stepDelayMs*/ 50)
        whenDragFinished()
    }

    function whenPositionedExternally()
    {
        timeline.externalPositioning = true
    }

    // Left of the markers.
    function whenHeaderTapped()
    {
        mouseClick(timeline, 50, headerMiddleY())
    }

    // Down from the header, left of the markers.
    function whenDraggedOnHeader(dy)
    {
        startDrag(Qt.point(50, headerMiddleY()), dy, /*stepDelayMs*/ 50)
        whenDragFinished()
    }

    // Horizontally, inside of the header, left of the markers.
    function whenPinchedOnHeader(scale)
    {
        const centerX = 60
        const centerY = headerMiddleY()
        const initialDistance = 20
        const steps = 5

        const sequence = touchEvent(timeline)
        sequence.press(0, timeline, centerX - initialDistance, centerY)
            .press(1, timeline, centerX + initialDistance, centerY)
            .commit()

        for (let i = 1; i <= steps; ++i)
        {
            const distance = initialDistance * (1 + (scale - 1) * i / steps)
            sequence.move(0, timeline, centerX - distance, centerY)
                .move(1, timeline, centerX + distance, centerY)
                .commit()
        }

        const finalDistance = initialDistance * scale
        sequence.release(0, timeline, centerX - finalDistance, centerY)
            .release(1, timeline, centerX + finalDistance, centerY)
            .commit()
    }

    function whenScrubberModeSet(value)
    {
        timeline.scrubberMode = value
    }

    // As the timeline controller follows the playback.
    function whenPositionChanged(deltaMs)
    {
        timeline.positionAtLive = false
        timeline.positionMs += deltaMs
    }

    // As the timeline controller switches to live.
    function whenPositionMovedToLive()
    {
        timeline.positionAtLive = true
    }

    function whenFlung(dy)
    {
        startDrag(Qt.point(50, 200), dy, /*stepDelayMs*/ 10)
        mouseRelease(timeline, dragPoint.x, dragPoint.y)
    }

    // Then.

    function thenDuration(durationMs)
    {
        tryCompare(timeline, "durationMs", durationMs)
    }

    // Within 1%.
    function thenDurationAbout(durationMs)
    {
        tryVerify(() => Math.abs(timeline.durationMs - durationMs) <= durationMs / 100)
    }

    function thenDurationShorter()
    {
        tryVerify(() => timeline.durationMs < initialDurationMs)
    }

    function thenDurationAtMost(durationMs)
    {
        verify(timeline.durationMs <= durationMs)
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

    // The window end follows live on frames, so it is awaited for the frame after the time passed.
    function thenWindowEndLaterBy(ms)
    {
        tryVerify(() => timeline.endTimeMs - initialEndTimeMs >= ms)
    }

    function thenWindowStart(timeMs)
    {
        tryCompare(timeline, "startTimeMs", Math.round(timeMs))
    }

    function thenWindowEnd(timeMs)
    {
        tryCompare(timeline, "endTimeMs", Math.round(timeMs))
    }

    function thenWindowStartAtLeast(timeMs)
    {
        verify(timeline.startTimeMs >= timeMs - 1)
    }

    function thenWindowStartEarlier()
    {
        tryVerify(() => timeline.startTimeMs < initialStartTimeMs)
    }

    function thenWindowEventually(startTimeMs, durationMs)
    {
        tryCompare(timeline, "startTimeMs", Math.round(startTimeMs))
        tryCompare(timeline, "durationMs", Math.round(durationMs))
    }

    function thenWindowCenteredAt(timeMs)
    {
        tryCompare(timeline, "startTimeMs", Math.round(timeMs - timeline.durationMs / 2))
    }

    function thenContains(timeMs, expected)
    {
        compare(timeline.contains(timeMs), expected)
    }

    function thenPositionInWholeMilliseconds()
    {
        verify(Number.isInteger(timeline.positionMs))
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

    function thenPositionAtLive()
    {
        tryCompare(timeline, "positionAtLive", true)
    }

    function thenPositionNotAtLive()
    {
        tryCompare(timeline, "positionAtLive", false)
    }

    function thenPositionNearNow()
    {
        tryVerify(() => Math.abs(timeline.positionMs - NxGlobals.syncNowMs()) <= 100)
    }

    // At the same fraction of the window as before.
    function thenPositionAtSameFraction()
    {
        thenTimeAtSameFraction(initialPositionMs)
        thenPosition(initialPositionMs)
    }

    function thenTimeAtSameFraction(timeMs)
    {
        const fraction = (timeMs - initialStartTimeMs) / initialDurationMs
        const newFraction = (timeMs - timeline.startTimeMs) / timeline.durationMs
        verify(Math.abs(newFraction - fraction) <= 0.001)
    }

    function thenPositioning(expected, timeoutMs = 5000)
    {
        tryCompare(timeline, "positioning", expected, timeoutMs)
    }

    function thenGestureActive(expected)
    {
        tryCompare(timeline, "gestureActive", expected)
    }

    function thenPositionLater()
    {
        tryVerify(() => timeline.positionMs > initialPositionMs)
    }

    function thenPositionAtBottomBound()
    {
        tryCompare(timeline, "positionMs", timeline.bottomBoundMs)
    }

    // At `scrubberLocation` of the window from its end, which is at the top.
    function thenPositionAtScrubber()
    {
        verify(Math.abs(scrubberOffset() - timeline.scrubberLocation) <= 0.001)
    }

    function thenPositionAtScrubberEventually()
    {
        tryVerify(() => Math.abs(scrubberOffset() - timeline.scrubberLocation) <= 0.001)
    }

    function thenWindowNotBeyondLive()
    {
        tryVerify(() => timeline.endTimeMs <= NxGlobals.syncNowMs())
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
        const timeScale = TestUtils.findById(timeline, "timeScale")
        verify(!!timeScale, "Object exists")
        return timeScale
    }

    // Milliseconds per pixel of the time scale, for the tolerances.
    function pixelMs()
    {
        return timeScaleItem().millisecondsPerPixel
    }

    // The point of the time on the time scale, in the timeline coordinates.
    function scalePointAt(timeMs)
    {
        const timeScale = timeScaleItem()
        return timeScale.mapToItem(timeline, timeScale.width / 2, timeScale.timeToPosition(timeMs))
    }

    // The middle of the header, above the time scale.
    function headerMiddleY()
    {
        return timeScaleItem().mapToItem(timeline, 0, 0).y / 2
    }

    // From the window end to the position, as a fraction of the window.
    function scrubberOffset()
    {
        return (timeline.endTimeMs - timeline.positionMs) / timeline.durationMs
    }

    function startDrag(point, dy, stepDelayMs)
    {
        const steps = 5
        mousePress(timeline, point.x, point.y)

        for (let i = 1; i <= steps; ++i)
            mouseMove(timeline, point.x, point.y + dy * i / steps, stepDelayMs, Qt.LeftButton)

        dragPoint = Qt.point(point.x, point.y + dy)
    }
}
