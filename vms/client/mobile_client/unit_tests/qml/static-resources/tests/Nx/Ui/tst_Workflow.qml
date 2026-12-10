// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Test
import Nx.Ui

TestCase
{
    id: testCase

    name: "Nx.Ui.Workflow"

    // Becomes null when the dialog is destroyed.
    property QtObject dialog: null

    when: windowShown
    visible: true
    width: 400
    height: 400

    function init()
    {
        failOnWarning(/.?/)
        windowContext.reset()
        mainWindow.reset()
        mainWindow.contentItem = testCase
        stackView.depth = 1
        stackView.currentItem = null
        popSpy.clear()
        replaceSpy.clear()
        backHandlerSpy.clear()
    }

    function cleanup()
    {
        dialog?.destroy()
    }

    function test_openStandardPopup()
    {
        dialog = Workflow.openStandardPopup("Title", "Message", testCase)
        verify(dialog, "Dialog exists")
        tryCompare(dialog, "opened", true)
        compare(TestUtils.findById(dialog, "title").text, "Title")
        compare(dialog.messages, ["Message"])
    }

    function test_dialogIsDestroyedWhenClosed_data()
    {
        return [
            {tag: "popup", open: () => Workflow.openStandardPopup("Title", "Message", testCase)},
            {
                tag: "dialog",
                open: () => Workflow.openStandardDialog(
                    "Title", "Message", ["OK"], /*disableAutoClose*/ false, testCase)
            },
        ]
    }

    function test_dialogIsDestroyedWhenClosed(data)
    {
        dialog = data.open()
        verify(dialog, "Dialog exists")
        tryCompare(dialog, "opened", true)

        dialog.close()
        tryCompare(testCase, "dialog", null)
    }

    function test_goBack_data()
    {
        return [
            {tag: "organization, other screen", organizationMode: true, screen: "menuScreen",
                opened: ["OrganizationScreen.qml"], backHandlerCount: 0},
            {tag: "organization, organization screen", organizationMode: true,
                screen: "organizationScreen", opened: [], backHandlerCount: 1},
            {tag: "organization, organization screen, Esc", organizationMode: true,
                screen: "organizationScreen", escKey: true, opened: [], backHandlerCount: 0},
            {tag: "organization, pushed screen", organizationMode: true, depth: 2,
                screen: "videoScreen", popped: true, opened: [], backHandlerCount: 0},
            {tag: "site, other screen", siteSession: true, screen: "menuScreen",
                opened: ["ResourcesScreen.qml"], backHandlerCount: 0},
            {tag: "site, resources screen", siteSession: true, screen: "resourcesScreen",
                opened: [], backHandlerCount: 1},
        ]
    }

    function test_goBack(data)
    {
        windowContext.sessionManager.hasActiveSession = !!data.siteSession
        windowContext.organizationSessionManager.active = !!data.organizationMode
        currentScreen.objectName = data.screen
        stackView.depth = data.depth ?? 1
        stackView.currentItem = currentScreen

        Workflow.goBack(/*isEscKeyPressed*/ !!data.escKey)

        compare(popSpy.count, data.popped ? 1 : 0)
        compare(replaceSpy.signalArguments.map(args => args[0].toString().split("/").pop()),
            data.opened)
        compare(backHandlerSpy.count, data.backHandlerCount)
    }

    // Workflow.js takes the screen stack from the scope of the caller.
    QtObject
    {
        id: stackView

        property int depth: 1
        property Item currentItem: null

        signal popCalled()
        signal replaceCalled(var item)

        function get(index, behavior)
        {
            return currentItem
        }

        function pop(item)
        {
            popCalled()
        }

        function replace(target, item, properties)
        {
            replaceCalled(item)
        }
    }

    Item { id: currentScreen }

    SignalSpy
    {
        id: popSpy

        target: stackView
        signalName: "popCalled"
    }

    SignalSpy
    {
        id: replaceSpy

        target: stackView
        signalName: "replaceCalled"
    }

    SignalSpy
    {
        id: backHandlerSpy

        target: mainWindow
        signalName: "backHandlerCalled"
    }
}
