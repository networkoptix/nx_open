// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Test

TestCase
{
    id: test

    name: "Nx.Screens.VideoScreen.VideoScreenController"

    // The directory of VideoScreenController has no qmldir, so the component is loaded by URL,
    // relative to VideoScreen, which the module resolves: from the resources or from
    // QML_IMPORT_PATH.
    readonly property url controllerUrl: new URL("private/VideoScreen/VideoScreenController.qml",
        Qt.createComponent("Nx.Screens", "VideoScreen").url.toString()).toString()

    property QtObject controller
    property QtObject interruptor

    QtObject
    {
        id: videoScreen

        property bool activePage: true
    }

    function init()
    {
        failOnWarning(/.?/)

        // There is no Cloud in the unit tests mode.
        ignoreWarning(/CloudCrossSystemManager.*invalid nullptr parameter/)
        // AudioController does not take the mock.
        ignoreWarning(/Unable to assign .* to nx::vms::client::mobile::SessionManager/)

        windowContext.reset()

        const component = Qt.createComponent(controllerUrl)
        compare(component.status, Component.Ready, component.errorString())
        controller = createTemporaryObject(component, test, {"videoScreen": videoScreen})
        interruptor = TestUtils.findById(controller, "playbackInterruptor")
        verify(interruptor)
    }

    // The interruptor reacts only to changes of `playable`, so it must be true in any session.
    function test_videoIsInterruptibleInSession_data()
    {
        return [
            {tag: "site", manager: "sessionManager", property: "hasConnectedSession"},
            {tag: "organization", manager: "organizationSessionManager", property: "active"},
        ]
    }

    function test_videoIsInterruptibleInSession(data)
    {
        verify(!interruptor.playable)

        windowContext[data.manager][data.property] = true
        verify(interruptor.playable)

        controller.forceVideoPause = true
        verify(!interruptor.playable)
        controller.forceVideoPause = false
        verify(interruptor.playable)

        controller.forceVideoStop = true
        verify(!interruptor.playable)
        controller.forceVideoStop = false
        verify(interruptor.playable)

        windowContext[data.manager][data.property] = false
        verify(!interruptor.playable)
    }
}
