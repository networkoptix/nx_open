// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtTest

import Nx.Test
import Nx.Ui

ControlTestCase
{
    id: test

    name: "Nx.Ui.UiContainer"

    component: UiContainer { width: 400; height: 400 }

    readonly property string kSite: "site"
    readonly property string kOrganization: "organization"
    readonly property string kNoSession: "none"

    property int initialLayoutMode

    function initTestCase()
    {
        initialLayoutMode = appContext.settings.forcedLayoutMode
    }

    function cleanup()
    {
        appContext.settings.forcedLayoutMode = initialLayoutMode
    }

    function test_implicitSize()
    {
        // No implicit size: the container fills the window.
        verify(control.width <= test.width)
        verify(control.height <= test.height)
    }

    function test_navigationBarVisible_data()
    {
        return [
            {tag: "bar, site", session: kSite, screen: "resourcesScreen", expected: true},
            {tag: "bar, organization", session: kOrganization, screen: "organizationScreen",
                expected: true},
            {tag: "bar, no session", session: kNoSession, screen: "resourcesScreen",
                expected: false},
            {tag: "rail, site", rail: true, session: kSite, screen: "resourcesScreen",
                expected: true},
            {tag: "rail, organization", rail: true, session: kOrganization,
                screen: "organizationScreen", expected: true},
            {tag: "rail, no session", rail: true, session: kNoSession, screen: "resourcesScreen",
                expected: false},
        ]
    }

    function test_navigationBarVisible(data)
    {
        windowContext.sessionManager.hasActiveSession = data.session === kSite
        windowContext.organizationSessionManager.active = data.session === kOrganization

        appContext.settings.forcedLayoutMode = data.rail ? LayoutMode.Medium : LayoutMode.Compact
        compare(LayoutController.hasSidePanels, !!data.rail)

        // UiController recognizes the screen by its object name.
        control.stackView.replace(null, screenComponent, {"objectName": data.screen},
            StackView.Immediate)
        compare(control.stackView.currentItem?.objectName, data.screen)

        compare(control.navigationBar.visible, data.expected)
    }

    Component
    {
        id: screenComponent

        Item {}
    }
}
