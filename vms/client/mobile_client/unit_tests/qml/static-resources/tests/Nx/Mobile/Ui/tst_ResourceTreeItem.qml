// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Mobile.Ui
import Nx.Test

import nx.vms.client.mobile

/**
 * The tree is empty: the models of the application need the window context or the Cloud, which do
 * not exist in the unit tests mode.
 */
ControlTestCase
{
    id: test

    name: "Nx.Mobile.Ui.ResourceTreeItem"

    component: ResourceTreeItem
    {
        width: test.width
        height: test.height

        treeModel: OrganizationTreeModel {}
    }

    function test_implicitSize()
    {
        skip("The item takes its size from the panel")
    }

    function test_defaultExpansionDoesNotWaitForGivenModel()
    {
        // The model is created before the item connects to it, so the expansion can't wait for
        // the model to report its contents.
        verify(!control.pendingDefaultExpand)
    }

    function givenEmptyTreeTexts()
    {
        control.emptyTreeText = "Empty"
        control.emptyTreeDescription = "Description"
    }

    function test_emptyTreeShowsNoPlaceholderByDefault()
    {
        // Nothing is searched, so "nothing found" is not shown either.
        verify(!control.loading)
        verify(!control.isFiltering)
        verify(!findById("loadingPlaceholder").visible)
        verify(!findById("emptyTreePlaceholder").visible)
    }

    function test_emptyTreeShowsGivenPlaceholder()
    {
        givenEmptyTreeTexts()

        verify(findById("emptyTreePlaceholder").visible)
        compare(findById("emptyTreePlaceholderContent").text, "Empty")
        compare(findById("emptyTreePlaceholderContent").description, "Description")
    }

    function test_searchWithoutResultsShowsNothingFound()
    {
        givenEmptyTreeTexts()
        control.isFiltering = true

        verify(findById("emptyTreePlaceholder").visible)
        compare(findById("emptyTreePlaceholderContent").text, "Nothing Found")
        compare(findById("emptyTreePlaceholderContent").description, "")
    }

    function test_loadingShowsPlaceholderInsteadOfTree()
    {
        givenEmptyTreeTexts()
        control.isFiltering = true
        control.loading = true

        verify(findById("loadingPlaceholder").visible)
        verify(!findById("emptyTreePlaceholder").visible)
        verify(!findById("scrollView").visible)
    }

    function test_searchIsShownByDefault()
    {
        verify(control.searchVisible)
        verify(findById("searchEdit").visible)
    }

    function test_searchCanBeHidden()
    {
        control.searchVisible = false

        verify(!findById("searchEdit").visible)
    }
}
