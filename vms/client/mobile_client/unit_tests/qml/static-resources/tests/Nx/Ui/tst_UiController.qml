// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls as Controls
import QtTest

import Nx.Controls
import Nx.Core
import Nx.Mobile
import Nx.Mobile.Controls
import Nx.Test
import Nx.Ui

import nx.vms.client.mobile

/**
 * Reactions of the UI to the Organization session. The Welcome Screen itself is not opened: it
 * needs the Cloud, which does not exist in the unit tests mode, so only its request is checked.
 */
TestCase
{
    id: test

    name: "Nx.Ui.UiController"

    when: windowShown
    visible: true
    width: 400
    height: 400

    function init()
    {
        failOnWarning(/.?/)
        windowContext.reset()
        mainWindow.reset()
        mainWindow.contentItem = test
        mainWindow.banner = createTemporaryObject(windowBanner, test)
        stackView.clear()
        welcomeScreenSpy.clear()
        logOutSpy.clear()
    }

    // The session is started and ended the way the real manager does it.

    function logIn()
    {
        windowContext.organizationSessionManager.organizationName = "Organization"
        windowContext.organizationSessionManager.active = true
        windowContext.organizationSessionManager.organizationChanged()
        tryVerify(() => !stackView.busy)
    }

    function endSession(reason)
    {
        windowContext.organizationSessionManager.active = false
        windowContext.organizationSessionManager.organizationName = ""
        windowContext.organizationSessionManager.organizationChanged()
        windowContext.organizationSessionManager.sessionEnded(reason)
    }

    function test_logInOpensOrganizationScreen()
    {
        logIn()

        compare(stackView.depth, 1)
        compare(stackView.currentItem.objectName, "organizationScreen")
        compare(stackView.currentItem.title, "Organization")
        compare(windowContext.deprecatedUiController.currentScreen, Controller.OrganizationScreen)
    }

    function test_defaultScreenIsOrganizationScreen()
    {
        logIn()
        const screen = stackView.currentItem

        // E.g. a screen opened over the Organization screen by a link is closed.
        stackView.push(otherScreen, {}, Controls.StackView.Immediate)
        Workflow.openDefaultScreen()
        tryVerify(() => !stackView.busy)

        // The screen is kept with its state.
        compare(stackView.depth, 1)
        compare(stackView.currentItem, screen)
        compare(welcomeScreenSpy.count, 0)
    }

    function test_logOutRequestsWelcomeScreen()
    {
        logIn()

        endSession(OrganizationSessionManager.LoggedOut)

        compare(welcomeScreenSpy.count, 1)
    }

    function test_logOutShowsNoBanner()
    {
        logIn()

        endSession(OrganizationSessionManager.LoggedOut)

        compare(mainWindow.banner.currentItem, null)
    }

    function test_siteSessionScreenIsKept()
    {
        logIn()

        // A site session, e.g. started by a link, opens its screen and ends the organization one.
        stackView.replace(null, siteScreen, Controls.StackView.Immediate)
        const screen = stackView.currentItem
        windowContext.sessionManager.hasSession = true
        endSession(OrganizationSessionManager.LoggedOut)

        compare(stackView.currentItem, screen)
        compare(welcomeScreenSpy.count, 0)
    }

    function test_welcomeScreenRequestEndsOrganizationSession()
    {
        logIn()
        const screen = stackView.currentItem

        // E.g. by a link to a Site.
        windowContext.deprecatedUiController.sessionsScreenRequested()

        // The Welcome Screen is not opened until the session ends.
        compare(logOutSpy.count, 1)
        compare(stackView.currentItem, screen)
    }

    function test_accessLossShowsBanner()
    {
        logIn()

        endSession(OrganizationSessionManager.AccessLost)

        compare(welcomeScreenSpy.count, 1)
        tryVerify(() => !!mainWindow.banner.currentItem)
        compare(mainWindow.banner.currentItem.text, "Failed to access organization")
        compare(mainWindow.banner.currentItem.type, Banner.Error)
    }

    function test_cloudLogOutShowsNoBanner()
    {
        logIn()

        endSession(OrganizationSessionManager.CloudLoggedOut)

        // The log out is explained by its own dialog or by the login screen.
        compare(welcomeScreenSpy.count, 1)
        compare(mainWindow.banner.currentItem, null)
    }

    StackView
    {
        id: stackView

        anchors.fill: parent
    }

    UiController
    {
        stackView: stackView
    }

    Component
    {
        id: windowBanner

        WindowBanner {}
    }

    SignalSpy
    {
        id: welcomeScreenSpy

        target: windowContext.deprecatedUiController
        signalName: "openSessionsScreenCalled"
    }

    Component
    {
        id: siteScreen

        Item
        {
            objectName: "resourcesScreen"

            property var filterIds //< Set when the screen is opened again.
        }
    }

    Component
    {
        id: otherScreen

        Item { objectName: "customConnectionScreen" }
    }

    SignalSpy
    {
        id: logOutSpy

        target: windowContext.organizationSessionManager
        signalName: "logOutCalled"
    }
}
