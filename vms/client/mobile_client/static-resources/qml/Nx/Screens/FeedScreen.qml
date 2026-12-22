// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Nx.Controls
import Nx.Core
import Nx.Core.Controls
import Nx.Items
import Nx.Mobile.Controls
import Nx.Screens.Feed
import Nx.Ui

import nx.vms.client.mobile

AdaptiveScreen
{
    id: feedScreen

    objectName: "feedScreen"

    required property FeedStateProvider feedState

    title: feed.title

    customBackHandler:
    {
        if (contentItem === notificationDetailsItem)
            return () => d.closeDetails()

        if (feed.filterPageOpened)
            return () => feed.back()

        return null
    }

    // The right (Details) panel mirrors `feed.selectedNotification`. Clear the selection whenever
    // AdaptiveScreen closes the panel (close button, auto-close, or cross-close), otherwise
    // `rightPanel.item` stays bound to the same `notificationDetailsItem` and a repeated tap on
    // the same card produces no `onItemChanged` — the panel would not reopen.
    onPanelClosed: (panel) =>
    {
        if (panel === rightPanel)
            feed.selectedNotification = null
    }

    contentItem: feed

    leftPanel
    {
        title: leftPanel.item?.title ?? ""
        color: ColorTheme.colors.dark5
        iconSource: "image://skin/24x24/Outline/filter_list.svg?primary=dark1"
        interactive: true
        visible: false
        item: feed.externalFilterRootPage ?? null
    }

    leftPanelButtonIndicator.visible: feed.filtered

    rightPanel
    {
        title: notificationDetailsItem.title
        color: ColorTheme.colors.dark5
        interactive: true
        item: LayoutController.hasSidePanels && feed.selectedNotification
            ? notificationDetailsItem
            : null

        onItemChanged:
        {
            if (rightPanel.item)
                feedScreen.showPanel(rightPanel)
        }
    }

    customLeftControl: ToolBarButton
    {
        id: backButton

        anchors.centerIn: parent
        visible: !!feedScreen.customBackHandler
        icon.source: "image://skin/24x24/Outline/arrow_back.svg?primary=%1"
            .arg(StyleHints.foregroundColorName)

        onClicked: feedScreen.customBackHandler()
    }

    customRightControl: IconButton
    {
        id: filterButton

        icon.source: "image://skin/24x24/Outline/filter_list.svg?primary=%1"
            .arg(StyleHints.foregroundColorName)
        icon.width: 24
        icon.height: 24

        indicator.visible: feed.filtered

        visible: feedScreen.contentItem === feed && feed.canOpenFilters

        onClicked: feed.openFilters()
    }

    // TODO: Should be right control, but tool bar does not work well with wide buttons.
    TextButton
    {
        parent: LayoutController.hasSidePanels ? leftPanel.availableHeaderArea : feedScreen.toolBar
        anchors.right: parent.right
        anchors.rightMargin: LayoutController.hasSidePanels ? 0 : 20
        anchors.verticalCenter: parent.verticalCenter

        action: LayoutController.hasSidePanels
            ? leftPanel.item?.availableAction ?? null
            : feedScreen.contentItem?.availableAction ?? null

        visible: !!action
    }

    Feed
    {
        id: feed

        feedState: feedScreen.feedState
        externalFiltersMode: LayoutController.hasSidePanels

        onSelectedNotificationChanged:
        {
            if (!selectedNotification || LayoutController.hasSidePanels)
                return

            feedScreen.contentItem = notificationDetailsItem
        }
    }

    SidePanelPopup
    {
        id: filterPopup

        screen: feedScreen
        edge: Qt.LeftEdge
        item: feed.externalFilterOpenedPage
        title: feed.externalFilterOpenedPage?.title ?? ""
        action: feed.externalFilterOpenedPage?.availableAction ?? null

        onClosed:
        {
            if (item)
                feed.back()
        }
    }

    NotificationDetailsItem
    {
        id: notificationDetailsItem

        notification: feed.selectedNotification
        gestureExclusionEnabled: LayoutController.isPortrait
            && feedScreen.isActive
            && feedScreen.contentItem === notificationDetailsItem
    }

    Connections
    {
        target: LayoutController

        function onFullscreenChanged()
        {
            if (!feedScreen.isActive)
                return

            if (!LayoutController.hasSidePanels)
                return

            if (LayoutController.fullscreen)
            {
                feedScreen.contentItem = notificationDetailsItem
            }
            else if (feedScreen.contentItem === notificationDetailsItem)
            {
                feedScreen.contentItem = feed
                feedScreen.showPanel(rightPanel)
            }
        }

        function onHasSidePanelsChanged()
        {
            if (!feedScreen.isActive)
                return

            if (feedScreen.contentItem === feed) //< Feed list fits any layout.
            {
                feed.selectedNotification = null
                return
            }

            if (!LayoutController.hasSidePanels)
                return

            if (LayoutController.fullscreen)
                return

            feedScreen.contentItem = feed
            if (rightPanel.item)
                feedScreen.showPanel(rightPanel)
        }
    }

    QtObject
    {
        id: d

        function closeDetails()
        {
            if (LayoutController.fullscreen)
                LayoutController.exitFullscreen()

            if (LayoutController.hasSidePanels)
                return

            feedScreen.contentItem = feed
            feed.selectedNotification = null
        }
    }
}
