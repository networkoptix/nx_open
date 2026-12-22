// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls

import Nx.Core
import Nx.Items
import Nx.Ui

/**
 * Feed with filters, whose items can be placed externally.
 */
Item
{
    id: feed

    required property QtObject feedState

    property QtObject pushManager: appContext.pushManager
    property var organizationsModel: null
    property var rootIndex: NxGlobals.invalidModelIndex()

    property bool externalFiltersMode: false
    readonly property Item externalFilterRootPage:
        d.externalFiltersShown ? filters.rootPage : null
    readonly property Item externalFilterOpenedPage:
        d.externalFiltersShown ? filters.openedPage : null

    readonly property bool filterPageOpened: d.showFilterPage
    readonly property bool canOpenFilters:
        !externalFiltersMode && d.filtersAvailable && !filterPageOpened

    readonly property string title: d.currentPage.title ?? ""
    readonly property Action availableAction: d.currentPage.availableAction ?? null

    property alias selectedNotification: view.selectedNotification
    readonly property alias filtered: view.filtered
    readonly property alias searching: view.searching

    function update()
    {
        view.update()
    }

    function openFilters()
    {
        if (canOpenFilters)
            d.showFilterPage = true
    }

    function back()
    {
        if (!filters.back())
            d.showFilterPage = false
    }

    function closeFilters()
    {
        filters.back()
        d.showFilterPage = false
    }

    onExternalFiltersModeChanged: closeFilters()

    FeedView
    {
        id: view

        readonly property string title: qsTr("Feed")

        anchors.fill: parent

        visible: !d.showFilterPage
        feedState: feed.feedState

        Binding on filterModel.filter { value: feed.pushManager.lastUsedFilter }
        filterModel.onFilterChanged: feed.pushManager.lastUsedFilter = filterModel.filter
    }

    ProxyItem
    {
        anchors.fill: parent

        target: filters.currentPage
        visible: d.showFilterPage
    }

    FeedFilters
    {
        id: filters

        status: view.filterModel.filter
        selectedSystemIds: view.filterModel.cloudSystemIds
        enabledSystemIds: feed.feedState.enabledSystemIds
        organizationsModel: feed.organizationsModel
        rootIndex: feed.rootIndex
        sitesFilterVisible: d.sitesFilterAvailable
        applyImmediately: feed.externalFiltersMode

        onEnabledSystemIdsChanged: d.setSites(view.filterModel.cloudSystemIds)

        onStatusSelected: (status) => view.filterModel.filter = status
        onSitesSelected: (systemIds) => d.setSites(systemIds)
    }

    onRootIndexChanged:
    {
        d.showFilterPage = false
        view.filterModel.cloudSystemIds = []
    }

    NxObject
    {
        id: d

        property bool showFilterPage: false
        readonly property Item currentPage: showFilterPage ? filters.currentPage : view
        readonly property bool sitesFilterAvailable: !!feed.organizationsModel
            && feed.rootIndex !== NxGlobals.invalidModelIndex()
            && feed.rootIndex !== feed.organizationsModel.sitesRoot

        readonly property bool filtersAvailable: feed.feedState.hasOsPermission
            && feed.feedState.notificationsEnabled
            && (feed.feedState.count !== 0 || feed.searching || feed.filtered)

        readonly property bool externalFiltersShown: feed.externalFiltersMode && filtersAvailable

        function setSites(systemIds)
        {
            view.filterModel.cloudSystemIds =
                systemIds.filter(id => feed.feedState.enabledSystemIds.includes(id))
        }

        onFiltersAvailableChanged:
        {
            if (filtersAvailable)
                return

            filters.discard()
            showFilterPage = false
        }
    }
}
