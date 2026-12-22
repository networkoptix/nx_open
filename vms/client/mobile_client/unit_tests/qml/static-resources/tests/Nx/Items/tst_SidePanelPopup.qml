// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtTest

import Nx.Items
import Nx.Test
import Nx.Ui

ControlTestCase
{
    id: test

    name: "Nx.Items.SidePanelPopup"

    // Fits both side panels with the minimum content area between them, and the popups must fit
    // into the window to be clicked.
    width: 1110

    component: SidePanelPopup
    {
        screen: adaptiveScreen
    }

    spiedSignals: ["closed"]

    property int initialLayoutMode

    function initTestCase()
    {
        initialLayoutMode = appContext.settings.forcedLayoutMode
    }

    function prepareMocks()
    {
        appContext.settings.forcedLayoutMode = LayoutMode.Expanded
        adaptiveScreen.leftPanel.item = createPage()
        adaptiveScreen.rightPanel.item = createPage()
        adaptiveScreen.showPanel(adaptiveScreen.leftPanel)
        adaptiveScreen.showPanel(adaptiveScreen.rightPanel)
        actionSpy.clear()
    }

    function cleanup()
    {
        appContext.settings.forcedLayoutMode = initialLayoutMode
    }

    function test_implicitSize()
    {
        skip("Sized by the side panel of the screen")
    }

    function test_shownWhileItemIsSet()
    {
        const dimmer = findById("dimmer")

        compare(control.visible, false)
        compare(dimmer.opened, false)

        control.item = createPage()
        tryCompare(control, "opened", true)
        compare(dimmer.opened, true)

        control.item = null
        tryCompare(signalSpy("closed"), "count", 1)
        compare(control.visible, false)
        compare(dimmer.opened, false)
    }

    function test_header_data()
    {
        return [
            {tag: "action", action: pageAction},
            {tag: "noAction", action: null},
        ]
    }

    function test_header(data)
    {
        control.title = "Sites"
        control.action = data.action
        control.item = createPage()
        tryCompare(control, "opened", true)
        compare(findById("popupPanel").title, "Sites")
        compare(findById("actionButton").visible, !!data.action)
    }

    function test_action()
    {
        control.action = pageAction
        control.item = createPage()
        tryCompare(control, "opened", true)

        mouseClick(findById("actionButton"))
        compare(actionSpy.count, 1)
        compare(signalSpy("closed").count, 0, "Closing is up to the action")
    }

    function test_geometry_data()
    {
        // The expected positions are horizontal, in the screen coordinates.
        return [
            {tag: "left", edge: Qt.LeftEdge,
                popupX: (panel, popup) => panel.x + panel.width + adaptiveScreen.spacing,
                dimmed: (popup) => [popup.x + popup.width, adaptiveScreen.width]},
            {tag: "right", edge: Qt.RightEdge,
                popupX: (panel, popup) => panel.x - adaptiveScreen.spacing - popup.width,
                dimmed: (popup) => [0, popup.x]},
        ]
    }

    function test_geometry(data)
    {
        control.edge = data.edge
        control.item = createPage()
        tryCompare(control, "opened", true)

        const sidePanel = rectOf(sidePanelAt(data.edge))
        const popup = rectOf(findById("popupPanel"))
        const dimmed = rectOf(findById("dimmer"))

        compare(popup.x, data.popupX(sidePanel, popup), "Next to the panel")
        compare([dimmed.x, dimmed.x + dimmed.width], data.dimmed(popup),
            "The rest of the screen is dimmed")
    }

    function test_close_data()
    {
        return [
            {tag: "closeButton", edge: Qt.LeftEdge,
                close: () => mouseClick(findById("closeButton", findById("popupPanel")))},
            {tag: "leftPanelHidden", edge: Qt.LeftEdge,
                close: () => { adaptiveScreen.leftPanel.visible = false }},
            {tag: "rightPanelHidden", edge: Qt.RightEdge,
                close: () => { adaptiveScreen.rightPanel.visible = false }},
        ]
    }

    function test_close(data)
    {
        control.edge = data.edge
        const page = createPage()
        control.item = page
        tryCompare(control, "opened", true)

        data.close()
        tryCompare(signalSpy("closed"), "count", 1)
        compare(control.visible, false)
        compare(control.item, page, "The host decides what to do with the item")
    }

    function test_oppositePanelHidden_data()
    {
        return [
            {tag: "left", edge: Qt.LeftEdge, opposite: Qt.RightEdge},
            {tag: "right", edge: Qt.RightEdge, opposite: Qt.LeftEdge},
        ]
    }

    function test_oppositePanelHidden(data)
    {
        control.edge = data.edge
        control.item = createPage()
        tryCompare(control, "opened", true)
        verify(sidePanelAt(data.opposite).visible, "Both panels are shown")

        sidePanelAt(data.opposite).visible = false
        compare(control.opened, true)
        compare(signalSpy("closed").count, 0)
    }

    function test_reopenAfterClose_data()
    {
        return test_close_data()
    }

    function test_reopenAfterClose(data)
    {
        control.edge = data.edge
        control.item = createPage()
        tryCompare(control, "opened", true)
        data.close()
        tryCompare(control, "visible", false)

        // What the host does on closing: the item is gone until the next one is opened.
        sidePanelAt(data.edge).visible = true
        control.item = null
        control.item = createPage()
        tryCompare(control, "opened", true)
    }

    function createPage()
    {
        const result = createTemporaryObject(pageComponent, test)
        verify(!!result, "Page is created")
        return result
    }

    function sidePanelAt(edge)
    {
        return edge === Qt.RightEdge ? adaptiveScreen.rightPanel : adaptiveScreen.leftPanel
    }

    function rectOf(item)
    {
        return item.mapToItem(adaptiveScreen, 0, 0, item.width, item.height)
    }

    AdaptiveScreen
    {
        id: adaptiveScreen

        anchors.fill: parent
        contentItem: Item {}
    }

    Component
    {
        id: pageComponent

        Item {}
    }

    Action
    {
        id: pageAction

        text: "Reset"
    }

    SignalSpy
    {
        id: actionSpy

        target: pageAction
        signalName: "triggered"
    }
}
