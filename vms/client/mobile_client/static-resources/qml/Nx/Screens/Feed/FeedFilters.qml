// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls

import Nx.Core
import Nx.Mobile.Controls

import nx.vms.client.mobile

/**
 * Provides feed filter pages to be placed externally.
 */
NxObject
{
    id: feedFilters

    readonly property Item currentPage: d.pages[d.pages.length - 1]
    readonly property Item rootPage: d.pages[0]

    // Top page opened over the root page, or null.
    readonly property Item openedPage: d.pages.length > 1 ? currentPage : null

    property var selectedSystemIds: []
    property int status: PushNotificationFilterModel.All

    property alias enabledSystemIds: sitesSelector.enabledSystemIds

    property alias organizationsModel: sitesSelector.organizationsModel
    property alias rootIndex: sitesSelector.rootIndex

    property alias sitesFilterVisible: sitesSelector.visible
    property alias applyImmediately: filterItem.applyImmediately

    signal sitesSelected(var systemIds)
    signal statusSelected(int status)

    function back()
    {
        if (!filterItem.selector)
            return false

        filterItem.apply()
        filterItem.selector = null
        return true
    }

    function discard()
    {
        filterItem.selector = null
    }

    onRootIndexChanged: discard()

    Item
    {
        id: filterList

        readonly property string title: qsTr("Filters")
        readonly property Action availableAction:
            (!sitesSelector.isDefaultValue || !statusSelector.isDefaultValue)
                ? resetAllAction
                : null

        Column
        {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 4

            FeedSitesSelector
            {
                id: sitesSelector

                onClicked: filterItem.selector = sitesSelector
                onApplied: (value) => feedFilters.sitesSelected(value)

                Binding on value
                {
                    value: feedFilters.selectedSystemIds
                }
            }

            FeedStatusSelector
            {
                id: statusSelector

                onClicked: filterItem.selector = statusSelector
                onApplied: (value) => feedFilters.statusSelected(value)

                Binding on value
                {
                    value: feedFilters.status
                }
            }
        }
    }

    OptionSelectorItem
    {
        id: filterItem

        readonly property Action availableAction: filterItem.canReset ? resetAction : null

        onApplyRequested: feedFilters.back()
    }

    Action
    {
        id: resetAction

        text: qsTr("Reset")

        onTriggered: filterItem.reset()
    }

    Action
    {
        id: resetAllAction

        text: qsTr("Reset All")

        onTriggered:
        {
            // Otherwise closing the open selector brings its value back.
            feedFilters.discard()

            feedFilters.sitesSelected(sitesSelector.unselectedValue)
            feedFilters.statusSelected(statusSelector.unselectedValue)
        }
    }

    NxObject
    {
        id: d

        // Stack-like structure of filter pages.
        readonly property list<Item> pages:
            filterItem.selector ? [filterList, filterItem] : [filterList]
    }
}
