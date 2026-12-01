// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtTest

import Nx.Items
import Nx.Test
import Nx.Ui

ControlTestCase
{
    id: testCase

    name: "Nx.Items.AdaptiveScreen"

    component: AdaptiveScreen
    {
        width: 400
        height: 400
        contentItem: Item {}
    }

    spiedSignals: ["panelClosed"]

    property int initialLayoutMode
    property var backHandlerArgument: null

    function initTestCase()
    {
        initialLayoutMode = appContext.settings.forcedLayoutMode
    }

    function cleanup()
    {
        LayoutController.exitFullscreen()
        appContext.settings.forcedLayoutMode = initialLayoutMode
    }

    function test_implicitSize()
    {
        // No implicit size: the screen fills the window.
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_layoutFollowsSidePanels()
    {
        const singlePaneLayout = findById("singlePaneLayout")
        const panelsLayout = findById("panelsLayout")
        compare(singlePaneLayout.visible, true)
        compare(panelsLayout.visible, false)

        showSidePanels()
        compare(singlePaneLayout.visible, false)
        compare(panelsLayout.visible, true)
    }

    function panelRows()
    {
        return [
            {tag: "left", panel: "leftPanel", buttonWanted: "leftPanelButtonWanted",
                buttonId: "leftPanelButton"},
            {tag: "right", panel: "rightPanel", buttonWanted: "rightPanelButtonWanted",
                buttonId: "rightPanelButton"},
        ]
    }

    function test_panelWithoutItemStaysHidden_data()
    {
        return panelRows()
    }

    function test_panelWithoutItemStaysHidden(data)
    {
        showSidePanels()
        const panel = control[data.panel]

        control.showPanel(panel)
        compare(panel.visible, false)
        compare(control[data.buttonWanted], false)
    }

    function test_panelWithoutItemDoesNotCloseOpposite()
    {
        showSidePanels()
        verify(control.width < findById("d").requiredPanelsWidth)
        control.leftPanel.item = createItem()
        control.showPanel(control.leftPanel)

        control.showPanel(control.rightPanel)
        compare(control.leftPanel.visible, true)
        compare(signalSpy("panelClosed").count, 0)
    }

    function test_showPanel_data()
    {
        return panelRows()
    }

    function test_showPanel(data)
    {
        showSidePanels()
        const panel = control[data.panel]
        panel.item = createItem()
        compare(panel.visible, false)

        control.showPanel(panel)
        compare(panel.visible, true)
        compare(signalSpy("panelClosed").count, 0)
    }

    function test_panelButtonIsWantedForHiddenPanel_data()
    {
        return panelRows()
    }

    function test_panelButtonIsWantedForHiddenPanel(data)
    {
        const panel = control[data.panel]
        panel.item = createItem()
        compare(control[data.buttonWanted], false)

        showSidePanels()
        compare(control[data.buttonWanted], true)

        panel.interactive = false
        compare(control[data.buttonWanted], false)

        panel.interactive = true
        control.showPanel(panel)
        compare(control[data.buttonWanted], false)
    }

    function test_panelButtonShowsPanel_data()
    {
        return panelRows()
    }

    function test_panelButtonShowsPanel(data)
    {
        showSidePanels()
        const panel = control[data.panel]
        panel.item = createItem()

        const button = findById(data.buttonId)
        tryCompare(button, "visible", true)

        mouseClick(button)
        tryCompare(panel, "visible", true)
    }

    function test_oppositePanelIsClosedWhenBothDoNotFit()
    {
        showSidePanels()
        verify(control.width < findById("d").requiredPanelsWidth)
        control.leftPanel.item = createItem()
        control.rightPanel.item = createItem()

        control.showPanel(control.leftPanel)
        control.showPanel(control.rightPanel)
        compare(control.leftPanel.visible, false)
        compare(control.rightPanel.visible, true)
        compare(signalSpy("panelClosed").count, 1)
        compare(signalSpy("panelClosed").signalArguments[0][0], control.leftPanel)
    }

    function test_bothPanelsAreShownWhenTheyFit()
    {
        showBothPanels("leftPanel", "rightPanel")
        compare(signalSpy("panelClosed").count, 0)
    }

    function test_lastOpenedPanelIsKeptWhenScreenGetsNarrow_data()
    {
        return [
            {tag: "right is opened last", first: "leftPanel", last: "rightPanel"},
            {tag: "left is opened last", first: "rightPanel", last: "leftPanel"},
        ]
    }

    function test_lastOpenedPanelIsKeptWhenScreenGetsNarrow(data)
    {
        showBothPanels(data.first, data.last)

        control.width = testCase.width
        tryCompare(control[data.first], "visible", false)
        compare(control[data.last].visible, true)
        compare(signalSpy("panelClosed").count, 1)
        compare(signalSpy("panelClosed").signalArguments[0][0], control[data.first])
    }

    function test_panelsAreHiddenInFullscreen()
    {
        showSidePanels()
        control.isActive = true
        control.leftPanel.item = createItem()
        control.rightPanel.item = createItem()
        control.showPanel(control.leftPanel)

        LayoutController.enterFullscreen()
        compare(control.leftPanel.visible, false)

        control.showPanel(control.rightPanel)
        compare(control.rightPanel.visible, false)

        LayoutController.exitFullscreen()
        compare(control.leftPanel.visible, true)
        compare(control.rightPanel.visible, false)
    }

    function test_splashIsOpenedByLeftControl()
    {
        const leftControl = findById("defaultLeftControl")
        compare(leftControl.visible, false)

        control.splashItem = createItem()
        verify(waitForPolish(Window.window))
        compare(leftControl.visible, true)

        mouseClick(leftControl)
        tryCompare(control.splash, "opened", true)
    }

    function test_splashIsClosedWhenSidePanelsAppear()
    {
        control.splashItem = createItem()
        control.splash.open()
        tryCompare(control.splash, "opened", true)

        showSidePanels()
        tryCompare(control.splash, "visible", false)
        compare(findById("defaultLeftControl").visible, false)
    }

    function test_customBackHandler()
    {
        backHandlerArgument = null
        control.customBackHandler = (isEscape) => { backHandlerArgument = isEscape }
        control.forceActiveFocus()
        verify(control.activeFocus)

        keyClick(Qt.Key_Escape)
        tryCompare(testCase, "backHandlerArgument", true)
    }

    /** Switches to a layout with the side panels. */
    function showSidePanels()
    {
        appContext.settings.forcedLayoutMode = LayoutMode.Expanded
    }

    /** Makes the screen wide enough for both panels and shows them in the given order. */
    function showBothPanels(first, last)
    {
        showSidePanels()
        control.width = findById("d").requiredPanelsWidth
        control[first].item = createItem()
        control[last].item = createItem()

        control.showPanel(control[first])
        control.showPanel(control[last])
        compare(control[first].visible, true)
        compare(control[last].visible, true)
    }

    function createItem()
    {
        const result = createTemporaryObject(itemComponent, testCase)
        verify(!!result, "Component exists")
        return result
    }

    Component
    {
        id: itemComponent

        Item {}
    }

    // The screen reads the stack of UiContainer by its id.
    StackView
    {
        id: stackView
    }
}
