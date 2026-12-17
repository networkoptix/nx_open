// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts

import Nx.Core
import Nx.Core.Controls
import Nx.Core.Handlers
import Nx.Items
import Nx.Mobile.Controls
import Nx.Ui

import nx.vms.client.core

import ".."

Item
{
    id: control

    enum ControlsVisibilityOverride
    {
        NoControlsOverride,
        ForceControlsVisible, //< E.g. while a menu is opened from the controls.
        ForceControlsHidden //< E.g. while a panel covering the controls is opened.
    }

    property VideoScreenController controller
    property bool showPlaybackControls: true
    property bool hasChunkNavigation: true
    property bool showCalendarControl: true

    // Whether the action button container should take place in the layouts. Cannot be replaced
    // with the `actionButtonContainer.visible` binding, since the container visibility is
    // controlled by LayoutItemProxy.
    property bool hasActionButton: false

    // The timeline, shown while `timelineShown`. In landscape it's reparented to the right edge
    // (to the left one, mirrored, in the left-handed mode), shifting the other controls aside by
    // its width. In portrait a horizontal view of it is shown under the bottom controls, while the
    // timeline itself is reparented to a hidden holder as tall as the view is wide. Its parent is
    // restored when it's no longer shown.
    property DataTimeline timeline: null
    property bool timelineShown: false

    readonly property bool hasSideTimeline:
        timelineShown && !!timeline && !LayoutController.isPortrait

    // Whether the side timeline is at the left edge, and the middle side controls at the right
    // one. The rest of the controls are never mirrored.
    readonly property bool leftHanded: StyleHints.leftHandedMode

    readonly property bool hasBottomTimeline:
        timelineShown && !!timeline && LayoutController.isPortrait

    // The item shown blurred under the timeline, normally the video.
    property Item timelineBackgroundSource

    // Whether a press started on the timeline is in progress. The items under the overlay should
    // ignore the input meanwhile: the timeline pointer handlers don't stop the press propagation,
    // e.g. a PinchHandler which activates while the press of the second finger is delivered.
    readonly property bool timelinePressed: timelinePressTracker.active
        || portraitTimelinePressTracker.active

    // Overrides the controls visibility driven by user activity. The controls hidden by the
    // override stay hidden after it is reset, until the user shows them.
    property int controlsVisibilityOverride: FullscreenControlsOverlay.NoControlsOverride

    property alias cameraTitle: cameraTitleLabel.text
    property alias cameraTimestampText: cameraTimestampLabel.text

    property alias menuButtonControl: menuButton

    property alias actionButtonContainer: overlayActionButtonContainer
    property alias actionVisualizerContainer: actionVisualizerContainer

    signal backButtonClicked()
    signal menuButtonClicked()
    signal exitFullscreenButtonClicked()
    signal calendarButtonClicked()

    property alias scrubbingActive: speedControl.pressed

    readonly property int tapRewindDistanceMs: 5000

    // Whether the user is seeking by double taps on the screen edges right now.
    readonly property bool tapRewindActive: leftTapRewindControl.indicatorShown
        || rightTapRewindControl.indicatorShown

    // Every tap seek reloads the media. The preloader is not shown while the user keeps tapping
    // and while the last seek is loading, but not longer than the suppression timeout.
    readonly property bool suppressPreloader: tapRewindActive || preloaderSuppressionTimer.running

    // 35% of the player width, but not narrower than 112 and not wider than 180.
    readonly property real tapRewindIndicatorWidth: Math.max(112, Math.min(180, width * 0.35))

    property alias defaultSpeed: speedControl.defaultSpeed

    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true

    function toggle()
    {
        opacityController.setOverlayVisible(!opacityController.overlayVisible)
    }

    function tapRewindHintText(sign, seekCount)
    {
        const durationMs = tapRewindDistanceMs * Math.max(1, seekCount)
        return sign + Duration.toString(durationMs, Duration.Seconds, Duration.Long)
    }

    function startTapRewind(otherSide)
    {
        otherSide.cancelTaps()
        otherSide.hideIndicator()
        preloaderSuppressionTimer.restart()

        if (!opacityController.keepShown)
            opacityController.setOverlayVisible(false)
    }

    function showDurationHint(durationMs)
    {
        const sign = durationMs > 0 ? "+" : "-"
        const durationString = Duration.toString(Math.abs(durationMs),
            Duration.DaysAndTime, Duration.Long, " ")

        hintBanner.showBanner("%1 %2"
            .arg(sign)
            .arg(durationString))
    }

    onVisibleChanged:
    {
        if (visible)
            opacityController.setOverlayVisible(true)
    }

    onControlsVisibilityOverrideChanged:
    {
        if (controlsVisibilityOverride === FullscreenControlsOverlay.ForceControlsHidden)
            opacityController.setOverlayVisible(false)
    }

    QtObject
    {
        id: opacityController

        property bool overlayVisible: true

        // Whether the controls are kept shown, e.g. while a menu is opened from them.
        readonly property bool keepShown: control.controlsVisibilityOverride
                === FullscreenControlsOverlay.ForceControlsVisible
            || speedControl.menuOpened
            || (portraitTimelineLoader.item?.gestureActive ?? false)
            || control.timelinePressed

        readonly property bool controlsShown: control.controlsVisibilityOverride
                !== FullscreenControlsOverlay.ForceControlsHidden
            && (overlayVisible || keepShown)

        // Opacity value expected for any overlay control or block unless otherwise specified.
        // While scrubbing or pressing a timeline, only the speed control or the timeline is shown.
        property real defaultControlsOpacity:
            controlsShown && !control.scrubbingActive && !control.timelinePressed
                ? 1.0
                : 0.0

        Behavior on defaultControlsOpacity
        {
            NumberAnimation
            {
                duration: 300
                easing.type: Easing.InOutQuad
            }
        }

        // Opacity value for the speed controller.
        property real speedControlOpacity:
            control.scrubbingActive || (controlsShown && !control.timelinePressed)
                ? 1.0
                : 0.0

        Behavior on speedControlOpacity
        {
            NumberAnimation
            {
                duration: 300
                easing.type: Easing.InOutQuad
            }
        }

        // Opacity value for the timelines.
        property real timelineOpacity: controlsShown && !control.scrubbingActive ? 1.0 : 0.0

        Behavior on timelineOpacity
        {
            NumberAnimation
            {
                duration: 300
                easing.type: Easing.InOutQuad
            }
        }

        function setOverlayVisible(value)
        {
            overlayVisible = value
            reportUserActivity()
        }

        function reportUserActivity()
        {
            if (keepShown)
                userInactivityTimer.stop()
            else if (overlayVisible)
                userInactivityTimer.restart()
        }

        onKeepShownChanged: reportUserActivity()
    }

    Timer
    {
        id: preloaderSuppressionTimer

        interval: 2000
        repeat: false
    }

    // Once the series is over and the media of the last seek is loaded, a later loading is not
    // caused by taps, so the preloader suppression ends early.
    function updatePreloaderSuppression()
    {
        if (!controller.preloaderRequired && !tapRewindActive)
            preloaderSuppressionTimer.stop()
    }

    onTapRewindActiveChanged: updatePreloaderSuppression()

    Connections
    {
        target: controller

        function onPreloaderRequiredChanged() { updatePreloaderSuppression() }
    }

    Timer
    {
        id: userInactivityTimer
        interval: 4000
        repeat: false

        onTriggered: opacityController.setOverlayVisible(false)
    }

    function isInTapRewindControl(position)
    {
        return [leftTapRewindControl, rightTapRewindControl].some(
            (item) => item.visible
                && item.enabled
                && item.contains(control.mapToItem(item, position)))
    }

    function isInTimeline(position)
    {
        return [landscapeTimelinePanel, portraitTimelineHolder].some(
            (item) => item.visible
                && item.enabled
                && item.contains(control.mapToItem(item, position)))
    }

    // Taps outside of the rewind tap controls toggle the controls immediately. The rewind tap
    // controls report their single taps themselves, after making sure no sequence follows. Taps on
    // the timeline are handled by the timeline only.
    PassiveTapHandler
    {
        onTapped: (eventPoint) =>
        {
            if (control.isInTapRewindControl(eventPoint.position)
                || control.isInTimeline(eventPoint.position))
            {
                return
            }

            leftTapRewindControl.cancelTaps()
            rightTapRewindControl.cancelTaps()
            control.toggle()
        }
    }

    // Rewind tap controls. Disabled while the controls are shown, then any tap outside of the
    // controls just hides them.
    FullscreenTapRewindControl
    {
        id: leftTapRewindControl

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.top: parent.top
        // At most half of the overlay, so the zones never overlap in portrait fullscreen.
        width: Math.min(implicitWidth, control.width / 2)
        indicatorWidth: tapRewindIndicatorWidth
        alignment: Qt.AlignLeft
        hintText: tapRewindHintText("-", seekCount)

        visible: showPlaybackControls
        enabled: !opacityController.controlsShown

        onTapped: control.toggle()
        onActivated:
        {
            startTapRewind(rightTapRewindControl)

            const skippedMs = controller.jumpDistance(-tapRewindDistanceMs)
            if (Math.abs(skippedMs) > tapRewindDistanceMs)
                showDurationHint(skippedMs)
        }
    }

    FullscreenTapRewindControl
    {
        id: rightTapRewindControl

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.top: parent.top
        // At most half of the overlay, so the zones never overlap in portrait fullscreen.
        width: Math.min(implicitWidth, control.width / 2)
        indicatorWidth: tapRewindIndicatorWidth
        alignment: Qt.AlignRight
        hintText: seekBlocked ? qsTr("You are in Live Mode") : tapRewindHintText("+", seekCount)
        // Same condition as in VideoScreenController.jumpDistance(), also true on pause in live.
        seekBlocked: controller.mediaPlayer.liveMode

        visible: showPlaybackControls
        enabled: !opacityController.controlsShown

        onTapped: control.toggle()
        onActivated:
        {
            startTapRewind(leftTapRewindControl)

            if (seekBlocked)
                return

            const skippedMs = controller.jumpDistance(tapRewindDistanceMs)
            if (Math.abs(skippedMs) > tapRewindDistanceMs)
                showDurationHint(skippedMs)
        }
    }

    ControlButton
    {
        id: pausedIndicator

        readonly property bool shown: control.showPlaybackControls
            && !opacityController.controlsShown
            && !control.scrubbingActive
            && !controller.playing

        opacity: shown ? 1 : 0
        visible: opacity > 0
        enabled: false
        suppressDisabledState: true

        foregroundColor: ColorTheme.transparent(ColorTheme.colors.light1, 0.5)
        backgroundColor: ColorTheme.transparent(ColorTheme.colors.dark3, 0.15)

        text: "PAUSED" //< Intentionally not translatable.

        icon.source: "image://skin/20x20/Solid/pause.svg"
        icon.width: 20
        icon.height: 20
        leftPadding: 6
        spacing: 0

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 16

        Behavior on opacity
        {
            NumberAnimation
            {
                duration: 300
                easing.type: Easing.InOutQuad
            }
        }
    }

    Item
    {
        id: controlsContainer

        anchors.fill: parent
        anchors.leftMargin: control.leftHanded ? landscapeTimelinePanel.width : 0
        anchors.rightMargin: control.leftHanded ? 0 : landscapeTimelinePanel.width

        visible: opacityController.defaultControlsOpacity > 0
        opacity: opacityController.defaultControlsOpacity

        // Top controls.
        GradientShadow
        {
            id: topControls

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            height: 120
            from: ColorTheme.transparent(ColorTheme.colors.dark3, 0.8)

            Item
            {
                id: topBar

                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 16
                height: 48

                OverlayControlButton
                {
                    id: backButton

                    anchors.top: parent.top
                    anchors.left: parent.left
                    icon.source: "image://skin/24x24/Outline/arrow_back.svg"

                    onClicked: control.backButtonClicked()
                }

                Column
                {
                    id: titleLabels

                    readonly property real maxWidth:
                        menuButton.x - (backButton.x + backButton.width) - 2 * 8

                    anchors.centerIn: parent
                    spacing: 5

                    Row
                    {
                        id: titleRow

                        anchors.horizontalCenter: parent.horizontalCenter
                        height: cameraTitleLabel.height

                        RecordingStatusIndicator
                        {
                            id: recordingStatusIndicator

                            anchors.verticalCenter: titleRow.verticalCenter
                            resource: controller.resource
                        }

                        Text
                        {
                            id: cameraTitleLabel

                            width: Math.min(implicitWidth,
                                titleLabels.maxWidth - recordingStatusIndicator.width)
                            font { pixelSize: 18; weight: Font.Medium }
                            color: StyleHints.foregroundColor
                            elide: Text.ElideRight
                        }
                    }

                    Text
                    {
                        id: cameraTimestampLabel

                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(implicitWidth, titleLabels.maxWidth)
                        font { pixelSize: 16; weight: Font.Normal }
                        color: StyleHints.foregroundColor
                        elide: Text.ElideRight
                    }
                }

                Item
                {
                    id: actionVisualizerContainer

                    anchors.top: titleLabels.bottom
                    anchors.horizontalCenter: titleLabels.horizontalCenter
                    anchors.margins: 8

                    width: Math.min(parent.width - anchors.margins * 2, implicitWidth)

                    implicitWidth: children[0]?.implicitWidth ?? 0
                    implicitHeight: children[0]?.implicitHeight ?? 0
                }

                OverlayControlButton
                {
                    id: menuButton

                    anchors.top: parent.top
                    anchors.right: parent.right
                    icon.source: "image://skin/24x24/Outline/more.svg"

                    onClicked: control.menuButtonClicked()
                }
            }
        }

        // Center controls.
        Row
        {
            id: centerControls

            visible: control.showPlaybackControls

            anchors.centerIn: parent
            spacing: 44

            ControlButton
            {
                id: jumpToPreviousChunkButton

                y: 10
                radius: 100
                foregroundColor: ColorTheme.colors.light4
                backgroundColor: ColorTheme.transparent(ColorTheme.colors.dark3, 0.5)
                icon.source: "image://skin/24x24/Outline/chunk_previous.svg"
                visible: control.hasChunkNavigation
                enabled: NxGlobals.isValidTime(controller.prevChunkMs)
                opacity: enabled ? 1 : 0.3

                onClicked:
                {
                    const skippedMs = controller.jumpToPreviousChunk()
                    if (skippedMs !== 0)
                        control.showDurationHint(skippedMs)
                }
            }

            ControlButton
            {
                id: playPauseButton

                implicitWidth: 64;
                implicitHeight: 64;
                radius: 100
                foregroundColor: ColorTheme.colors.light4
                backgroundColor: ColorTheme.transparent(ColorTheme.colors.dark3, 0.5)
                icon.source: controller.playing
                    ? "image://skin/24x24/Outline/pause.svg"
                    : "image://skin/24x24/Outline/play_small.svg"
                icon.width: 44
                icon.height: 44

                onClicked:
                {
                    if (controller.playing)
                        controller.pause()
                    else
                        controller.play()
                }
            }

            ControlButton
            {
                id: jumpToNextChunkButton

                y: 10
                radius: 100
                foregroundColor: ColorTheme.colors.light4
                backgroundColor: ColorTheme.transparent(ColorTheme.colors.dark3, 0.5)
                icon.source: "image://skin/24x24/Outline/chunk_future.svg"
                visible: control.hasChunkNavigation
                enabled: !controller.playingLive
                opacity: enabled ? 1 : 0.3

                onClicked:
                {
                    const skippedMs = controller.jumpToNextChunk()
                    if (skippedMs !== 0)
                        control.showDurationHint(skippedMs)
                }
            }
        }
    }

    Item
    {
        anchors.fill: parent
        anchors.leftMargin: control.leftHanded ? landscapeTimelinePanel.width : 0
        anchors.rightMargin: control.leftHanded ? 0 : landscapeTimelinePanel.width

        visible: opacityController.defaultControlsOpacity > 0
            || opacityController.speedControlOpacity > 0
            || opacityController.timelineOpacity > 0

        // Middle side controls, at the edge opposite to the side timeline.
        Column
        {
            id: sideControls

            // Mirrors the anchors only, to the right edge.
            LayoutMirroring.enabled: control.leftHanded

            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            visible: !LayoutController.isPortrait

            LayoutItemProxy
            {
                target: calendarButton
                visible: control.showCalendarControl
            }

            LayoutItemProxy
            {
                target: overlayActionButtonContainer
                visible: control.hasActionButton
            }
        }

        GradientShadow
        {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right

            // In portrait, 44 pixels above the top of the bottom controls.
            height: LayoutController.isPortrait
                ? parent.height - portraitBottomControlsLayout.y + 44
                : 100
            from: "transparent"
            to: ColorTheme.transparent(ColorTheme.colors.dark3, 0.8)
            opacity: opacityController.defaultControlsOpacity
        }

        // Bottom controls landscape layout.
        RowLayout
        {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 16

            visible: !LayoutController.isPortrait

            LayoutItemProxy
            {
                target: overlayLiveButton
            }

            Item
            {
                Layout.fillWidth: true
            }

            // Takes the space left by the other controls, so they don't extend under the timeline.
            LayoutItemProxy
            {
                id: landscapeSpeedControlProxy

                Layout.fillWidth: true
                Layout.minimumWidth: 200
                Layout.preferredWidth: 400
                Layout.maximumWidth: 400

                target: speedControl
                // Keeps its place while hidden by a timeline press, so the timeline doesn't move.
                visible: control.showPlaybackControls
                    && (opacityController.speedControlOpacity > 0 || control.timelinePressed)
            }

            Item
            {
                Layout.fillWidth: true
            }

            LayoutItemProxy
            {
                target: exitFullscreenButton
            }
        }

        // Bottom controls portrait layout.
        ColumnLayout
        {
            id: portraitBottomControlsLayout

            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 16

            anchors.bottomMargin: control.hasBottomTimeline
                ? (portraitTimelineHolder.height + spacing)
                : anchors.margins

            visible: LayoutController.isPortrait

            spacing: 16

            LayoutItemProxy
            {
                Layout.fillWidth: true

                target: speedControl
                // Keeps its place while hidden by a timeline press, so the timeline doesn't move.
                visible: control.showPlaybackControls
                    && (opacityController.speedControlOpacity > 0 || control.timelinePressed)
            }

            RowLayout
            {
                Layout.fillWidth: true

                spacing: 8

                LayoutItemProxy
                {
                    target: overlayLiveButton
                }

                LayoutItemProxy
                {
                    target: calendarButton
                    visible: control.showCalendarControl
                }

                LayoutItemProxy
                {
                    target: overlayActionButtonContainer
                    visible: control.hasActionButton
                }

                Item
                {
                    Layout.fillWidth: true
                }

                LayoutItemProxy
                {
                    target: exitFullscreenButton
                }
            }
        }

        Item
        {
            id: portraitTimelineHolder

            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right

            implicitHeight: portraitTimelineLoader.implicitHeight

            visible: control.hasBottomTimeline
            opacity: opacityController.timelineOpacity
            layer.enabled: opacity < 1.0

            // Not interactive as soon as the controls start hiding, as the timeline panel.
            enabled: opacityController.controlsShown

            BlurredBackdrop
            {
                anchors.fill: parent

                source: control.hasBottomTimeline ? control.timelineBackgroundSource : null
                sourceRect: source?.mapFromItem(portraitTimelineHolder.parent,
                    portraitTimelineHolder.x, portraitTimelineHolder.y,
                    portraitTimelineHolder.width, portraitTimelineHolder.height)
                    ?? Qt.rect(0, 0, 0, 0)
            }

            Loader
            {
                id: portraitTimelineLoader

                anchors.fill: parent
                active: control.hasBottomTimeline

                sourceComponent: HorizontalTimelineProxy
                {
                    timeline: control.timeline
                }
            }

            // Above the timeline, see the tracker of the timeline panel.
            Item
            {
                anchors.fill: parent

                PointHandler { id: portraitTimelinePressTracker }
            }

            // The timeline gets the same scale as the view: it keeps its scale when resized,
            // around the current position or its center, like on any other resize.
            Item
            {
                id: bottomTimelineHolder

                visible: false
                width: portraitTimelineLoader.width
                height: portraitTimelineLoader.width
            }
        }
    }

    // The timeline at the side edge, over the blurred video.
    Item
    {
        id: landscapeTimelinePanel

        // Moves the panel to the left edge and mirrors the timeline in it.
        LayoutMirroring.enabled: control.leftHanded
        LayoutMirroring.childrenInherit: true

        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: control.hasSideTimeline ? timelineContainer.implicitWidth : 0

        visible: control.hasSideTimeline && opacity > 0
        opacity: opacityController.timelineOpacity
        layer.enabled: opacity < 1.0

        // Not interactive as soon as the controls start hiding, when the rewind tap controls
        // become enabled.
        enabled: opacityController.controlsShown

        BlurredBackdrop
        {
            anchors.fill: parent

            source: control.hasSideTimeline ? control.timelineBackgroundSource : null
            sourceRect: source?.mapFromItem(control,
                landscapeTimelinePanel.x, landscapeTimelinePanel.y,
                landscapeTimelinePanel.width, landscapeTimelinePanel.height) ?? Qt.rect(0, 0, 0, 0)
        }

        Item
        {
            id: timelineContainer

            anchors.fill: parent
            implicitWidth: children[0]?.implicitWidth ?? 0

            Binding
            {
                target: control.timeline
                property: "parent"
                value: control.hasSideTimeline ? timelineContainer : bottomTimelineHolder
                when: control.hasSideTimeline || control.hasBottomTimeline
                restoreMode: Binding.RestoreBindingOrValue
            }
        }

        // Above the timeline, so it gets a press before any timeline handler can grab it. It only
        // grabs passively, so it doesn't prevent anything from handling the press.
        Item
        {
            anchors.fill: parent

            PointHandler { id: timelinePressTracker }
        }
    }

    Item
    {
        id: overlayActionButtonContainer

        implicitWidth: 48
        implicitHeight: 48

        opacity: opacityController.defaultControlsOpacity
        enabled: opacity > 0
    }

    LEDButton
    {
        id: overlayLiveButton

        implicitHeight: 48

        opacity: opacityController.defaultControlsOpacity
        enabled: opacity > 0

        leftPadding: 12
        rightPadding: 12

        backgroundColor: ColorTheme.transparent(ColorTheme.colors.dark3, 0.5)

        text: "LIVE" //< Intentionally not translatable.
        font.pixelSize: 14

        checked: controller.playingLive

        onClicked:
        {
            if (controller.playingLive)
                controller.pause()
            else
                controller.playLive()
        }
    }

    OverlayControlButton
    {
        id: calendarButton

        icon.source: "image://skin/24x24/Solid/calendar.svg"

        opacity: opacityController.defaultControlsOpacity
        enabled: opacity > 0

        onClicked: control.calendarButtonClicked()
    }

    OverlayControlButton
    {
        id: exitFullscreenButton

        icon.source: "image://skin/24x24/Outline/compress.svg"

        opacity: opacityController.defaultControlsOpacity
        enabled: opacity > 0

        onClicked: control.exitFullscreenButtonClicked()
    }

    SpeedControl
    {
        id: speedControl

        opacity: opacityController.speedControlOpacity
        color: ColorTheme.transparent(ColorTheme.colors.dark3, 0.5)
        margins: 2
        radius: 6
        expanded: true

        expandedWidth: LayoutController.isPortrait
            ? portraitBottomControlsLayout.width
            : landscapeSpeedControlProxy.width

        displayCollapseButton: false

        forced1x: controller.playingLive
        paused: !controller.playing

        onMoved:
            controller.setSpeed(speed)

        // Reflect the actual playback speed so the control stays correct when the speed is
        // changed elsewhere (e.g. the normal-mode controls).
        Binding
        {
            target: speedControl
            property: "speed"
            value: controller.speed
            when: !speedControl.pressed
            restoreMode: Binding.RestoreNone
        }

        // To block camera swipe if the speed control is dragged.
        DragHandler { target: null }
    }

    Rectangle
    {
        id: hintBanner

        // Lives outside of the controls container to stay visible while the controls are hidden,
        // but is placed under the camera title.
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: landscapeTimelinePanel.visible
            ? (control.leftHanded ? 1 : -1) * landscapeTimelinePanel.width / 2
            : 0
        y: topControls.y + topBar.y + titleLabels.y + titleLabels.height + 8
            + (controlsContainer.visible ? actionVisualizerContainer.implicitHeight : 0)

        width: hintText.implicitWidth + 20
        height: hintText.implicitHeight + 12

        radius: 4
        color: ColorTheme.transparent(ColorTheme.colors.dark3, 0.5)

        opacity: 0
        visible: opacity > 0

        Behavior on opacity
        {
            NumberAnimation
            {
                duration: 200
                easing.type: Easing.InOutQuad
            }
        }

        Text
        {
            id: hintText

            anchors.centerIn: parent

            font { pixelSize: 16; weight: Font.Normal }
            color: ColorTheme.colors.light4
        }

        Timer
        {
            id: hideTimer

            interval: 2000
            repeat: false
            onTriggered: hintBanner.opacity = 0
        }

        function showBanner(text)
        {
            hintText.text = text
            opacity = 1
            hideTimer.restart()
        }
    }

    MouseArea
    {
        anchors.fill: parent
        hoverEnabled: true

        onPressed: (mouse) =>
        {
            opacityController.reportUserActivity()
            mouse.accepted = false
        }
    }

    Component.onCompleted:
    {
        userInactivityTimer.start()
    }

    // Components.

    // The specified area of `source` (in its coordinates), blurred.
    component BlurredBackdrop: Item
    {
        id: backdrop

        property Item source
        property rect sourceRect

        ShaderEffectSource
        {
            id: backdropTexture

            sourceItem: backdrop.source
            sourceRect: backdrop.sourceRect

            visible: false //< Only a texture for the blur.
        }

        MultiEffect
        {
            anchors.fill: backdrop

            source: backdropTexture
            autoPaddingEnabled: false
            blurEnabled: true
            blur: 1.0
            blurMax: 32
        }
    }

    component OverlayControlButton: ControlButton
    {
        implicitWidth: 48
        implicitHeight: 48
        foregroundColor: ColorTheme.colors.light4
        backgroundColor: ColorTheme.transparent(ColorTheme.colors.dark3, 0.5)
    }
}
