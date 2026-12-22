// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Mobile
import Nx.Mobile.Ui
import Nx.Test
import Nx.Ui

ControlTestCase
{
    name: "Nx.Mobile.Ui.ScreenNavigationBar"

    component: ScreenNavigationBar {}

    readonly property string kView: "switchToResourcesScreenButton"
    readonly property string kSearch: "switchToEventSearchMenuScreenButton"
    readonly property string kFeed: "switchToFeedScreenButton"
    readonly property string kMenu: "switchToMenuScreenButton"
    readonly property string kAddServer: "addServerButton"
    readonly property string kSettings: "settingsButton"
    readonly property string kLogout: "logoutButton"
    readonly property var kButtons: [kView, kSearch, kFeed, kMenu, kAddServer, kSettings, kLogout]

    property int initialLayoutMode

    function initTestCase()
    {
        initialLayoutMode = appContext.settings.forcedLayoutMode
    }

    function cleanup()
    {
        appContext.settings.forcedLayoutMode = initialLayoutMode
    }

    // Organization rows with the site permissions check that the organization mode ignores them.
    function test_buttons_data()
    {
        return [
            {tag: "bar, site", sitePermissions: true,
                expected: [kView, kSearch, kFeed, kMenu]},
            {tag: "bar, organization", organizationMode: true, sitePermissions: true,
                expected: [kView, kFeed, kMenu]},
            {tag: "rail, site", rail: true, sitePermissions: true,
                expected: [kView, kSearch, kFeed, kAddServer, kSettings, kLogout]},
            {tag: "rail, site without permissions", rail: true,
                expected: [kView, kFeed, kSettings, kLogout]},
            {tag: "rail, organization", rail: true, organizationMode: true, sitePermissions: true,
                expected: [kView, kFeed, kSettings, kLogout]},
        ]
    }

    function test_buttons(data)
    {
        const site = windowContext.mainSystemContext
        site.hasViewBookmarksPermission = !!data.sitePermissions
        site.hasSearchObjectsPermission = !!data.sitePermissions
        site.featureAccess.canUseDeployByQrFeature = !!data.sitePermissions
        windowContext.organizationSessionManager.active = !!data.organizationMode

        appContext.settings.forcedLayoutMode = data.rail ? LayoutMode.Medium : LayoutMode.Compact

        compare(kButtons.filter(id => findById(id).visible), data.expected)
    }

    function test_viewSelected_data()
    {
        return [
            {tag: "site", screen: Controller.ResourcesScreen},
            {tag: "organization", organizationMode: true, screen: Controller.OrganizationScreen},
        ]
    }

    function test_viewSelected(data)
    {
        windowContext.organizationSessionManager.active = !!data.organizationMode
        windowContext.deprecatedUiController.currentScreen = data.screen

        verify(findById(kView).isSelected, "View is not selected")
    }
}
