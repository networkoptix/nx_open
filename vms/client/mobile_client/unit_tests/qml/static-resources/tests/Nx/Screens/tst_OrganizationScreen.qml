// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Screens
import Nx.Test

import nx.vms.client.mobile

/**
 * The tree of the Organization is not shown: its structureWatcher is null in the mock, as C++
 * does not take a mock object. For the same reason the selected resources are not opened here:
 * the screen passes them to C++, which shows them as in the Site mode.
 */
ControlTestCase
{
    id: test

    name: "Nx.Screens.OrganizationScreen"

    component: OrganizationScreen
    {
        width: test.width
        height: test.height
    }

    function test_implicitSize()
    {
        skip("The screen takes its size from the window")
    }

    function test_titleIsOrganizationName()
    {
        windowContext.organizationSessionManager.organizationName = "Organization"
        compare(control.title, "Organization")

        windowContext.organizationSessionManager.organizationName = "Renamed organization"
        compare(control.title, "Renamed organization")
    }

    function test_resourcesPanelTitleIsOrganizationName()
    {
        windowContext.organizationSessionManager.organizationName = "Organization"

        compare(control.splashTitle, "Organization")
        compare(control.leftPanel.title, "Organization")
    }

    function test_resourcesPanelHasOrganizationTree()
    {
        compare(control.splashItem, control.resourceTree)
        compare(control.leftPanel.item, control.resourceTree)
        verify(control.resourceTree.treeModel instanceof OrganizationTreeModel)
    }

    function test_resourceTreeIsLoadingUntilSessionIsLoaded()
    {
        const tree = control.resourceTree
        verify(tree.loading)

        windowContext.organizationSessionManager.loaded = true
        verify(!tree.loading)

        // The next session is loaded anew.
        windowContext.organizationSessionManager.loaded = false
        verify(tree.loading)
    }

    function test_resourceTreeHasNoSearch()
    {
        const tree = control.resourceTree

        verify(!tree.searchVisible)
        verify(!findById("searchEdit", tree).visible)
    }

    function test_resourceTreeWithoutSitesShowsNoSites()
    {
        // The panel with the tree is hidden here, the placeholder is checked by the test of the
        // tree. This one checks what it shows.
        const placeholder = findById("emptyTreePlaceholderContent", control.resourceTree)
        compare(placeholder.text, "No Sites")
        compare(placeholder.description, "Connect a site to the organization to access it here")
    }

    function test_siteSessionProgressIsNotShown()
    {
        verify(!findById("loadingDummy").visible)
    }

    // The screen is the only one in the stack, as it replaces the others.
    QtObject
    {
        id: stackView

        readonly property int depth: 1
    }
}
