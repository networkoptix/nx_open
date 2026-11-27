// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Screens
import Nx.Test

ControlTestCase
{
    id: test

    name: "Nx.Screens.MenuScreen"

    component: MenuScreen
    {
        width: test.width
        height: test.height
    }

    function init()
    {
        initBase()
        stopSessionSpy.target = windowContext.sessionManager
        stopSessionSpy.clear()
        logOutSpy.clear()
        replaceSpy.clear()
    }

    function test_implicitSize()
    {
        skip("The screen takes its size from the window")
    }

    function startSession(data = {})
    {
        windowContext.sessionManager.systemName = "Site"
        windowContext.sessionManager.isCloudSession = !!data.cloudSession
        windowContext.mainSystemContext.userWatcher.userFullName = "Local User"
        windowContext.organizationSessionManager.organizationName = "Organization"
        windowContext.organizationSessionManager.active = !!data.organizationMode
        cloudUserProfileWatcher.fullName = "Cloud User"
        cloudUserProfileWatcher.shortName = "Cloud U."

        // The list view lays out the buttons on polish.
        verify(waitForPolish(Window.window))
    }

    function test_disconnectButtonShowsSession_data()
    {
        return [
            {tag: "local session", name: "Site", user: "Local User"},
            {tag: "cloud session", cloudSession: true, name: "Site", user: "Cloud User"},
            {tag: "organization", organizationMode: true, name: "Organization",
                user: "Cloud U."},
        ]
    }

    function test_disconnectButtonShowsSession(data)
    {
        startSession(data)
        compare(findById("disconnectButton").text, data.name)
        compare(findById("loggedAsText").text, `Logged in as ${data.user}`)
    }

    function test_disconnectButton_data()
    {
        return [
            {tag: "site", stopSessionCount: 1, logOutCount: 0},
            {tag: "organization", organizationMode: true, stopSessionCount: 0, logOutCount: 1},
        ]
    }

    function test_disconnectButton(data)
    {
        startSession(data)
        mouseClick(findById("disconnectButton"))
        compare(stopSessionSpy.count, data.stopSessionCount)
        compare(logOutSpy.count, data.logOutCount)
        compare(replaceSpy.count, 0)
    }

    function test_settingsButton()
    {
        startSession()
        mouseClick(findById("settingsButton"))
        compare(replaceSpy.count, 1)
        compare(replaceSpy.signalArguments[0][0].toString().split("/").pop(), "SettingsScreen.qml")
        compare(stopSessionSpy.count, 0)
        compare(logOutSpy.count, 0)
    }

    function test_addServerButtonVisibility_data()
    {
        return [
            {tag: "site", deployByQr: true, visible: true},
            {tag: "site without deploy by QR", deployByQr: false, visible: false},
            {tag: "organization", organizationMode: true, deployByQr: true, visible: false},
        ]
    }

    function test_addServerButtonVisibility(data)
    {
        startSession(data)
        windowContext.mainSystemContext.featureAccess.canUseDeployByQrFeature = data.deployByQr
        compare(findById("addServerButton").visible, data.visible)
    }

    // The screen is the only one in the stack, as it replaces the others.
    QtObject
    {
        id: stackView

        readonly property int depth: 1

        // Only reports the call, the screen is not opened.
        signal replaceCalled(var item)

        function replace(target, item, properties)
        {
            replaceCalled(item)
        }
    }

    SignalSpy
    {
        id: stopSessionSpy

        signalName: "stopSessionByUserCalled"
    }

    SignalSpy
    {
        id: logOutSpy

        target: windowContext.organizationSessionManager
        signalName: "logOutCalled"
    }

    SignalSpy
    {
        id: replaceSpy

        target: stackView
        signalName: "replaceCalled"
    }
}
