// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Models
import Nx.Test

import nx.vms.client.core

ControlTestCase
{
    id: testCase

    name: "Nx.Items.SiteList"

    component: SiteList
    {
        width: 300
        height: 300
        siteModel: LinearizationListModel {}
    }

    function test_implicitSize()
    {
        // No implicit size: the list fills its parent.
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_cellsInRow()
    {
        control.width = 0
        compare(control.cellsInRow, 1)

        control.width = control.maxCellWidth
        compare(control.cellsInRow, 1)

        control.width = control.maxCellWidth + 1
        compare(control.cellsInRow, 2)

        control.width = control.maxCellWidth * 2 + 1
        compare(control.cellsInRow, 3)
    }

    function test_cellsFillWidthBetweenMargins_data()
    {
        return [
            {tag: "one cell", cellsInRow: 1},
            {tag: "two cells", cellsInRow: 2},
            {tag: "three cells", cellsInRow: 3},
        ]
    }

    function test_cellsFillWidthBetweenMargins(data)
    {
        control.leftMargin = 20
        control.rightMargin = 10
        control.width = control.maxCellWidth * data.cellsInRow
        compare(control.cellsInRow, data.cellsInRow)

        const spacingWidth = control.horizontalSpacing * (data.cellsInRow - 1)
        compare(control.cellWidth * data.cellsInRow + spacingWidth, control.width - 30)
    }

    function test_textIsEscapedWithoutSearch()
    {
        compare(control.highlightMatchingText("<Site>"), "&lt;Site&gt;")
    }

    function test_searchTextIsHighlighted()
    {
        control.searchText = "sit"

        // The match keeps its case and gets a tag around it, the text outside it is escaped.
        const highlighted = control.highlightMatchingText("<Site>")
        verify(highlighted.startsWith("&lt;"), highlighted)
        verify(highlighted.endsWith("e&gt;"), highlighted)
        verify(/<font[^>]*>Sit<\/font>/.test(highlighted), highlighted)
        compare(highlighted.replace(/<\/?font[^>]*>/g, ""), "&lt;Site&gt;")

        compare(control.highlightMatchingText("<Other>"), "&lt;Other&gt;")

        control.searchText = ""
        compare(control.highlightMatchingText("<Site>"), "&lt;Site&gt;")
    }

    function test_sectionsAreShownInSitesTabAndInSearch()
    {
        control.currentTab = OrganizationsModel.SitesTab
        compare(control.showSections, true)

        control.currentTab = OrganizationsModel.OrganizationsTab
        compare(control.showSections, false)

        control.searchText = "site"
        compare(control.showSections, true)
    }
}
