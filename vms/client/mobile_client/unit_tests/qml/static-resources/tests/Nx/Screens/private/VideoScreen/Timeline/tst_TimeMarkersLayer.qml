// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Core
import Nx.Core.Items
import Nx.Test

TestCase
{
    id: test

    name: "Nx.Screens.VideoScreen.Timeline.TimeMarkersLayer"

    // Required for the mouse events, since they reach only a visible item of the shown window.
    when: windowShown
    visible: true
    width: 400
    height: 400

    readonly property real kMinuteMs: 60 * 1000
    readonly property real kHourMs: 60 * kMinuteMs

    // The directory of TimeMarkersLayer has no qmldir, so the component is loaded by URL, relative
    // to VideoScreen, which the module resolves: from the resources or from QML_IMPORT_PATH.
    readonly property url layerUrl: new URL("private/VideoScreen/Timeline/TimeMarkersLayer.qml",
        Qt.createComponent("Nx.Screens", "VideoScreen").url.toString()).toString()

    property Item markersLayer

    // Live doesn't move during a test, unless the test moves it.
    property real nowMs: 0

    // Set as the timeline sets it on the requests of the layer.
    property real positionMs: 0
    property bool positionAtLive: true

    // The height of the Live marker, recorded when it is dragged.
    property real liveMarkerHeight: 0

    property point dragPoint
    property bool dragging: false

    // The parent of the layer, with a header above the time scale, as in the timeline.
    Item
    {
        id: timeline

        width: 200
        height: 400

        Item
        {
            id: content

            y: 23
            width: timeline.width
            height: timeline.height - y

            TimeScale
            {
                id: timeScale

                anchors.right: content.right
                width: 76
                height: content.height
            }
        }
    }

    function init()
    {
        failOnWarning(/.?/)
        timeScale.durationMs = kHourMs //< Some tests change it.
    }

    // A drag left unfinished by a test is finished, not to affect the next one.
    function cleanup()
    {
        if (dragging)
            whenDragFinished()
    }

    // The Live marker, over the header. Dragged into the window, its line is under the pointer.

    function test_liveMarkerDragInsideOfHeaderKeepsLive()
    {
        givenWindowEndAboveLive(/*pixels*/ 0)
        givenLayer()
        whenExternalMarkerDragStarted(8) //< From the middle of the marker, as high as the header.
        thenPositionAtLive()
        thenMarkerDisplayedAtLive()
    }

    function test_liveMarkerDragDisplaysMarkerUnderPointer()
    {
        givenWindowEndAboveLive(/*pixels*/ 0)
        givenLayer()
        whenExternalMarkerDragStarted(50)
        thenMarkerUnderPointer()
    }

    function test_liveMarkerDragSetsPositionUnderPointer()
    {
        givenWindowEndAboveLive(/*pixels*/ 0)
        givenLayer()
        whenExternalMarkerDragged(50)
        thenPositionUnderPointer()
    }

    function test_liveMarkerDragBeyondLiveKeepsPositionAtLive()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragStarted(50)
        thenPositionAtLive()
    }

    function test_liveMarkerDragBeyondLiveDisplaysMarkerUnderPointer()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragStarted(50)
        thenMarkerUnderPointer()
    }

    function test_liveMarkerDragBeyondLiveReadsLive()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragStarted(50)
        thenMarkerReadsLive(true)
    }

    function test_liveMarkerDragBeyondLiveKeepsMarkerAsThinAsLive()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragStarted(50)
        thenMarkerAsThinAsLiveMarker(true)
    }

    function test_liveMarkerDragBeyondLiveKeepsMarkerHeightIfLiveMarkerIsImprecise()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        givenImpreciseExternalMarker()
        whenExternalMarkerDragStarted(50)
        thenMarkerReadsLive(true)
        thenMarkerAsHighAsUsual()
    }

    function test_liveMarkerReleasedBeyondLiveIsDisplayedAtLive()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragged(50)
        thenPositionAtLive()
        thenMarkerDisplayedAtLive()
    }

    function test_liveMarkerDragPastLiveSetsPositionUnderPointer()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragged(150)
        thenPositionUnderPointer()
    }

    function test_liveMarkerDragPastLiveReadsTime()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragStarted(150)
        thenMarkerReadsLive(false)
    }

    function test_liveMarkerDragPastLiveMakesMarkerTallerThanLive()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragStarted(150)
        thenMarkerAsThinAsLiveMarker(false)
    }

    function test_liveMarkerHeldBeyondLiveReadsTimeOnceLivePassesIt()
    {
        givenWindowDuration(kMinuteMs) //< 10 pixels are less than 2 seconds.
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        whenExternalMarkerDragStarted(100) //< About 10 pixels beyond live.
        whenLivePassesPointer()
        thenPositionUnderPointer()
        thenMarkerUnderPointer()
        thenMarkerReadsLive(false)
    }

    // The time marker.

    function test_markerDragBeyondLiveDisplaysMarkerWhereDragged()
    {
        givenWindowEndAboveLive(/*pixels*/ 100)
        givenLayer()
        givenPositionBeforeLive(/*pixels*/ 50)
        whenMarkerDragStarted(-100)
        thenPositionAtLive()
        thenMarkerBelowWindowEndByPixels(50)
    }

    // The last seconds before live are striped on the chunk bar too, but they are not live.
    function test_markerDragInLastSecondsReadsTime()
    {
        givenWindowDuration(kMinuteMs) //< 10 pixels are less than 2 seconds.
        givenWindowEndAboveLive(/*pixels*/ 0)
        givenLayer()
        givenPositionBeforeLive(/*pixels*/ 100)
        whenMarkerDragStarted(-90)
        thenMarkerReadsLive(false)
    }

    function test_markerReleasedInLastSecondsSetsPosition()
    {
        givenWindowDuration(kMinuteMs) //< 10 pixels are less than 2 seconds.
        givenWindowEndAboveLive(/*pixels*/ 0)
        givenLayer()
        givenPositionBeforeLive(/*pixels*/ 100)
        whenMarkerDragged(-90)
        thenPositionBeforeLiveByPixels(10)
    }

    // Given.

    function givenWindowDuration(durationMs)
    {
        timeScale.durationMs = durationMs
    }

    function givenWindowEndAboveLive(pixels)
    {
        nowMs = NxGlobals.syncNowMs()
        timeScale.startTimeMs =
            nowMs + pixels * timeScale.millisecondsPerPixel - timeScale.durationMs
    }

    // At live, with the window at live.
    function givenLayer()
    {
        const component = Qt.createComponent(layerUrl)
        compare(component.status, Component.Ready)

        positionMs = nowMs
        positionAtLive = true

        markersLayer = createTemporaryObject(component, timeline, {
            width: timeline.width,
            height: timeline.height,
            timeScale: timeScale,
            positionMs: Qt.binding(() => test.positionMs),
            positionAtLive: Qt.binding(() => test.positionAtLive),
            windowAtLive: true})

        verify(!!markersLayer, "Component exists")
        markersLayer.positionRequested.connect(setPosition)
        waitForRendering(markersLayer)
    }

    // As in the fullscreen mode: the Live marker is as high as the time marker.
    function givenImpreciseExternalMarker()
    {
        markersLayer.preciseExternalMarker = false
    }

    // As the timeline controller follows the playback.
    function givenPositionBeforeLive(pixels)
    {
        positionAtLive = false
        positionMs = nowMs - pixels * timeScale.millisecondsPerPixel
    }

    // When.

    // From the middle of the marker; down for a positive `dy`.
    function whenExternalMarkerDragStarted(dy)
    {
        liveMarkerHeight = findMarker("externalTimeMarker").height
        startDrag(markerPoint("externalTimeMarker"), dy)
    }

    function whenExternalMarkerDragged(dy)
    {
        whenExternalMarkerDragStarted(dy)
        whenDragFinished()
    }

    // From the middle of the marker; down for a positive `dy`.
    function whenMarkerDragStarted(dy)
    {
        startDrag(markerPoint("timeMarker"), dy)
    }

    function whenMarkerDragged(dy)
    {
        whenMarkerDragStarted(dy)
        whenDragFinished()
    }

    function whenDragFinished()
    {
        mouseRelease(test, dragPoint.x, dragPoint.y, Qt.LeftButton, Qt.NoModifier, /*delay*/ 50)
        dragging = false
    }

    // Without moving the pointer. The position at live follows, as in the timeline.
    function whenLivePassesPointer()
    {
        const pointerMs = timeUnderPointer()
        tryVerify(() => NxGlobals.syncNowMs() > pointerMs + timeScale.millisecondsPerPixel)

        nowMs = NxGlobals.syncNowMs()
        if (positionAtLive)
            positionMs = nowMs

        Window.window.update() //< The layer may react on the next frame.
        waitForRendering(markersLayer)
    }

    // Then.

    function thenPositionAtLive()
    {
        verify(positionAtLive, "The position is at live")
    }

    // Within two pixels.
    function thenPositionBeforeLiveByPixels(pixels)
    {
        verify(!positionAtLive, "The position is not at live")

        const pixelMs = timeScale.millisecondsPerPixel
        const expectedMs = nowMs - pixels * pixelMs
        verify(Math.abs(positionMs - expectedMs) <= 2 * pixelMs,
            `The position is ${(nowMs - positionMs) / pixelMs} pixels before live`)
    }

    // The time at the pointer along the time scale, within two pixels.
    function thenPositionUnderPointer()
    {
        verify(!positionAtLive, "The position is not at live")

        const pixelMs = timeScale.millisecondsPerPixel
        const expectedMs = timeUnderPointer()
        verify(Math.abs(positionMs - expectedMs) <= 2 * pixelMs,
            `The position is ${(expectedMs - positionMs) / pixelMs} pixels below the pointer`)
    }

    // The time marker and its line, within two pixels.
    function thenMarkerUnderPointer()
    {
        verify(!markersLayer.isOutside, "The marker is inside of the window")

        const pointerY = markersLayer.mapFromItem(test, dragPoint.x, dragPoint.y).y
        verify(Math.abs(markersLayer.lineY - pointerY) <= 2,
            `The line is ${markersLayer.lineY - pointerY} pixels below the pointer`)
    }

    // The time marker and its line, within two pixels.
    function thenMarkerBelowWindowEndByPixels(pixels)
    {
        verify(!markersLayer.isOutside, "The marker is inside of the window")

        const lineOffset = markersLayer.lineY - timeScale.mapToItem(markersLayer, 0, 0).y
        verify(Math.abs(lineOffset - pixels) <= 2,
            `The line is ${lineOffset} pixels below the window end`)
    }

    // The Live marker.
    function thenMarkerDisplayedAtLive()
    {
        verify(markersLayer.isAhead, "The marker is displayed at live")
    }

    // The time marker, inside of the window.
    function thenMarkerReadsLive(expected)
    {
        verify(!markersLayer.isOutside, "The marker is inside of the window")

        compare(visibleTexts(findMarker("timeMarker")).includes("Live"), expected)
    }

    // The time marker, inside of the window.
    function thenMarkerAsThinAsLiveMarker(expected)
    {
        verify(!markersLayer.isOutside, "The marker is inside of the window")
        compare(findMarker("timeMarker").height === liveMarkerHeight, expected)
    }

    // The time marker, inside of the window.
    function thenMarkerAsHighAsUsual()
    {
        verify(!markersLayer.isOutside, "The marker is inside of the window")
        compare(findMarker("timeMarker").height, markersLayer.markerHeight)
    }

    // Helpers.

    // As the timeline sets the position: a time from live on is live.
    function setPosition(timeMs)
    {
        positionAtLive = timeMs === -1 || timeMs >= nowMs
        positionMs = positionAtLive ? nowMs : timeMs
    }

    function timeUnderPointer()
    {
        return timeScale.positionToTime(
            timeScale.mapFromItem(test, dragPoint.x, dragPoint.y).y)
    }

    function findMarker(id)
    {
        const marker = TestUtils.findById(markersLayer, id)
        verify(!!marker, "Object exists")
        return marker
    }

    // The middle of the marker with the specified id, in the test coordinates.
    function markerPoint(id)
    {
        const marker = findMarker(id)
        return marker.mapToItem(test, marker.width / 2, marker.height / 2)
    }

    // The texts of the visible Text items of the item and of its descendants.
    function visibleTexts(item)
    {
        const texts = item instanceof Text && item.visible && item.text ? [item.text] : []
        for (const child of item.children)
            texts.push(...visibleTexts(child))

        return texts
    }

    function startDrag(point, dy)
    {
        const steps = 5
        mousePress(test, point.x, point.y)
        dragging = true

        for (let i = 1; i <= steps; ++i)
            mouseMove(test, point.x, point.y + dy * i / steps, /*delay*/ 50, Qt.LeftButton)

        dragPoint = Qt.point(point.x, point.y + dy)
    }
}
