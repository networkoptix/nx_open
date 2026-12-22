// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

import Nx.Core
import Nx.Core.Controls
import Nx.Controls
import Nx.Items
import Nx.Mobile
import Nx.Mobile.Controls
import Nx.Models
import Nx.Mobile.Ui.Sheets
import Nx.Screens.Feed
import Nx.Ui

import nx.vms.client.core

import "private/SessionsScreen"

AdaptiveScreen
{
    id: sessionsScreen

    objectName: "sessionsScreen"

    property var rootIndex: NxGlobals.invalidModelIndex()
    property var selectedOrganizationIndex:
    {
        if (state !== inPartnerOrOrgState)
            return null

        var idx = rootIndex
        while (idx && idx !== NxGlobals.invalidModelIndex())
        {
            const t = accessor.getData(idx, "type")
            if (t === OrganizationsModel.Organization)
                return idx

            idx = idx.parent
        }

        return null
    }

    // Shared state for selected tab - controls both sidebar and horizontal tabs
    property int selectedTab: OrganizationsModel.SitesTab

    property var rootType
    readonly property string inPartnerOrOrgState: "inPartnerOrOrg"
    readonly property bool searching: !!siteList.searchText
    readonly property bool localSitesVisible: state !== inPartnerOrOrgState
        && (selectedTab === OrganizationsModel.SitesTab || !cloudUserProfileWatcher.isOrgUser)

    property bool selectedOrgHasFolders: false

    function refreshHasFolders()
    {
        selectedOrgHasFolders = selectedOrganizationIndex != null
            && organizationsModel.hasFolders(selectedOrganizationIndex)
    }

    contentItem: sessionsScreenContent

    overlayItem: MouseArea
    {
        id: searchCanceller

        onPressed: (mouse) =>
        {
            mouse.accepted = false
            searchField.resetFocus()
        }
    }

    leftPanel
    {
        title: qsTr("Resources")
        color: ColorTheme.colors.dark5
        iconSource: "image://skin/24x24/Outline/resource_tree.svg?primary=dark1"
        item:
        {
            if (LayoutController.hasSidePanels
                && sessionsScreen.selectedOrganizationIndex != null
                && sessionsScreen.selectedOrgHasFolders)
            {
                return navigationPanel
            }

            return null
        }
    }

    rightPanel
    {
        visible: false
        title: feed.title
        color: ColorTheme.colors.dark5
        iconSource: feedStateProvider.buttonIconSource
        item:
        {
            if (rootIndex === NxGlobals.invalidModelIndex()
                || rootIndex === organizationsModel.sitesRoot)
            {
                return null
            }

            return feed
        }

        backButton
        {
            visible: feed.filterPageOpened

            onClicked: feed.back()
        }

        menuButton
        {
            icon.source: "image://skin/24x24/Outline/filter_list.svg?primary=%1"
                .arg(StyleHints.foregroundColorName)
            visible: feed.canOpenFilters
            indicator.visible: feed.filtered

            onClicked: feed.openFilters()
        }

        onItemChanged:
        {
            if (!rightPanel.item)
                rightPanel.visible = false
        }

        onVisibleChanged:
        {
            if (visible)
                Qt.callLater(() => feed.update()) //< Update after the feed is opened.
            else
                feed.closeFilters()
        }
    }

    rightPanelButtonIndicator
    {
        text: feedStateProvider.buttonIconIndicatorText
        visible: !!feedStateProvider.buttonIconIndicatorText
    }

    customLeftControl: ToolBarButton
    {
        id: leftButton

        anchors.centerIn: parent
        icon.source: "image://skin/32x32/Outline/avatar.svg"
        icon.width: 32
        icon.height: 32
    }

    titleUnderlineVisible: breadcrumb.canBeShown

    customBackHandler:
        (isEscKeyPressed) =>
        {
            // With side panels the Feed is in the right panel, not the content.
            if (feed.filterPageOpened && (contentItem === feed || rightPanel.visible))
            {
                feed.back()
                return
            }

            if (contentItem === feed)
            {
                sessionsScreen.contentItem = sessionsScreenContent
                return
            }

            if (rootIndex === NxGlobals.invalidModelIndex() && !searching && !isEscKeyPressed)
                Workflow.goBack(isEscKeyPressed)
            else
                goBack()
        }

    StackView.onActivated:
    {
        forceActiveFocus()
        resetSearch()
    }

    customRightControl: ToolBarButton
    {
        id: rightButton

        icon.source: "image://skin/24x24/Outline/settings.svg?primary=%1"
            .arg(StyleHints.foregroundColorName)
        icon.width: 24
        icon.height: 24
    }

    Connections
    {
        target: LayoutController

        function onHasSidePanelsChanged()
        {
            if (LayoutController.hasSidePanels && sessionsScreen.contentItem === feed)
                sessionsScreen.contentItem = sessionsScreenContent
        }
    }

    // When leftPanel.item transitions null -> non-null (e.g. returning to landscape),
    // Binding.RestoreBindingOrValue in AdaptiveScreen restores a stale `false` that was
    // captured before the state transitioned to loggedIn/inPartnerOrOrg. This handler fires
    // after the Binding has already deactivated, so re-applying the state's intent here sticks.
    Connections
    {
        target: leftPanel

        function onItemChanged()
        {
            if (!leftPanel.item)
                return

            leftPanel.visible = sessionsScreen.state === "loggedIn"
                || sessionsScreen.state === sessionsScreen.inPartnerOrOrgState
        }
    }

    onSelectedOrganizationIndexChanged:
    {
        sessionsScreen.refreshHasFolders()

        // Restore left panel visibility after navigation. The user may have closed the panel
        // at a deeper level. Navigating away from the organization should bring the panel back.
        if (leftPanel.item && selectedOrganizationIndex === null)
            leftPanel.visible = true
    }

    states:
    [
        State
        {
            name: "watchingFeed"
            when: sessionsScreen.contentItem === feed

            PropertyChanges
            {
                sessionsScreen
                {
                    title: feed.filterPageOpened
                        ? feed.title
                        : "%1 - %2"
                            .arg(feed.title)
                            .arg(accessor.getData(linearizationListModel.sourceRoot, "display"))
                }

                leftButton
                {
                    icon.source: "image://skin/24x24/Outline/arrow_back.svg?primary=%1"
                        .arg(StyleHints.foregroundColorName)
                    icon.width: 24
                    icon.height: 24
                    onClicked: sessionsScreen.customBackHandler(/*isEscKeyPressed*/ false)
                }

                rightButton
                {
                    icon.source: "image://skin/24x24/Outline/filter_list.svg?primary=%1"
                        .arg(StyleHints.foregroundColorName)
                    visible: feed.canOpenFilters

                    indicator.visible: feed.filtered

                    onClicked: feed.openFilters()
                }
            }
        },

        State
        {
            name: "loggedIn"
            when: appContext.cloudStatusWatcher.status !== CloudStatusWatcher.LoggedOut
                && rootIndex === NxGlobals.invalidModelIndex()

            PropertyChanges
            {
                leftButton
                {
                    imageSource: cloudUserProfileWatcher.avatarUrl
                    onClicked: Workflow.openCloudSummaryScreen(cloudUserProfileWatcher)
                }
                sessionsScreen
                {
                    title: qsTr("Welcome, %1!").arg(cloudUserProfileWatcher.fullName)
                    leftPanel.visible: !!leftPanel.item
                }
                rightButton
                {
                    icon.source: "image://skin/24x24/Outline/settings.svg?primary=%1"
                        .arg(StyleHints.foregroundColorName)
                    onClicked: Workflow.openSettingsScreen(/*push*/ true)
                }
                systemTabs.visible: !loadingIndicator.visible
                    && cloudUserProfileWatcher.isOrgUser
                    && (organizationsModel.hasChannelPartners
                        || organizationsModel.hasOrganizations)
            }
        },

        State
        {
            name: "loggedOut"
            when: appContext.cloudStatusWatcher.status === CloudStatusWatcher.LoggedOut
                && rootIndex === NxGlobals.invalidModelIndex()

            PropertyChanges
            {
                leftButton
                {
                    icon.source: "image://skin/24x24/Outline/account_box.svg?primary=%1"
                        .arg(StyleHints.foregroundColorName)
                    icon.width: 24
                    icon.height: 24
                    width: 36
                    height: 36
                    backgroundColor: ColorTheme.colors.dark7
                    onClicked: Workflow.openCloudLoginScreen()
                }
                sessionsScreen
                {
                    title: ""
                    leftPanel.visible: false
                }
                rightButton
                {
                    icon.source: "image://skin/24x24/Outline/settings.svg?primary=%1"
                        .arg(StyleHints.foregroundColorName)
                    onClicked: Workflow.openSettingsScreen(/*push*/ true)
                }
                systemTabs.visible: false
            }
        },

        State
        {
            name: "inPartnerOrOrg"
            when: rootIndex !== NxGlobals.invalidModelIndex()
                && rootIndex !== organizationsModel.sitesRoot

            PropertyChanges
            {
                leftButton
                {
                    icon.source: "image://skin/24x24/Outline/arrow_back.svg?primary=%1"
                        .arg(StyleHints.foregroundColorName)
                    icon.width: 24
                    icon.height: 24
                    onClicked: goBack()
                }
                sessionsScreen
                {
                    title: searchField.displayText
                        ? ""
                        : accessor.getData(sessionsScreen.rootIndex, "display")
                    leftPanel.visible: !!leftPanel.item
                }

                rightButton
                {
                    visible: !emptyListPlaceholder.visible && !LayoutController.hasSidePanels
                    icon.source: feedStateProvider.buttonIconSource

                    indicator.text: feedStateProvider.buttonIconIndicatorText
                    indicator.visible: feedStateProvider.buttonIconIndicatorText.length !== 0

                    onClicked:
                    {
                        sessionsScreen.contentItem = feed
                        Qt.callLater(() => feed.update()) //< Update after the feed is opened.
                    }
                }

                systemTabs.visible: false
            }
        }
    ]

    SystemsModel
    {
        id: systemsModel
    }

    OrganizationsModel
    {
        id: organizationsModel

        statusWatcher: cloudUserProfileWatcher.statusWatcher
        systemsModel: systemsModel
    }

    ModelDataAccessor
    {
        id: accessor

        model: organizationsModel
    }

    LinearizationListModel
    {
        id: linearizationListModel

        sourceModel: organizationsModel
        autoExpandAll: sessionsScreen.searching
        onAutoExpandAllChanged:
        {
            if (!autoExpandAll)
                collapseAll()
        }

        Component.onCompleted: resetSourceRoot()

        function resetSourceRoot()
        {
            linearizationListModel.sourceRoot = Qt.binding(
                () =>
                {
                    if (sessionsScreen.searching
                        && sessionsScreen.rootIndex !== NxGlobals.invalidModelIndex()
                        && sessionsScreen.rootIndex !== organizationsModel.sitesRoot)
                    {
                        return NxGlobals.invalidModelIndex()
                    }

                    return (localSitesVisible
                        && !sessionsScreen.searching
                        && sessionsScreen.rootIndex === NxGlobals.invalidModelIndex())
                            ? organizationsModel.sitesRoot
                            : sessionsScreen.rootIndex
                })
        }
    }

    Feed
    {
        id: feed

        feedState: FeedStateProvider
        {
            id: feedStateProvider

            iconColor: LayoutController.hasSidePanels
                ? "dark1"
                : StyleHints.foregroundColorName
            cloudSystemIds: organizationsModel.childSystemIds(sessionsScreen.rootIndex)
        }

        organizationsModel: organizationsModel
        rootIndex: sessionsScreen.rootIndex

        onSelectedNotificationChanged:
        {
            if (!selectedNotification || !selectedNotification.url)
                return

            windowContext.uriHandler.handleUrl(selectedNotification.url)
        }
    }

    // TODO: Should be right control, but tool bar does not work well with wide buttons.
    TextButton
    {
        parent: LayoutController.hasSidePanels
            ? rightPanel.availableHeaderArea
            : sessionsScreen.toolBar
        anchors.right: parent.right
        anchors.rightMargin: LayoutController.hasSidePanels ? 0 : 20
        anchors.verticalCenter: parent.verticalCenter

        padding: 0
        visible: !!action
        action: LayoutController.hasSidePanels
            ? rightPanel.item?.availableAction ?? null
            : sessionsScreen.contentItem?.availableAction ?? null
    }

    NavigationPanel
    {
        id: navigationPanel

        hasChannelPartners: organizationsModel.hasChannelPartners
        hasOrganizations: organizationsModel.hasOrganizations

        organizationsModel: organizationsModel
        searchText: siteList.searchText
        selectedOrganizationIndex: sessionsScreen.selectedOrganizationIndex

        onOrganizationNodeClicked: (nodeId) =>
        {
            const nodeIndex = organizationsModel.indexFromNodeId(nodeId)
            if (nodeIndex !== NxGlobals.invalidModelIndex())
            {
                const nodeType = accessor.getData(nodeIndex, "type")
                if (nodeType === OrganizationsModel.System)
                    sessionsScreen.openSystem(nodeIndex)
                else
                    goInto(nodeIndex)
            }
        }
    }

    Item
    {
        id: sessionsScreenContent

        property bool currentRootLoading: false
        property bool waitingForLastOpened: appGlobalState.lastOpenedNodeId !== NxGlobals.uuid("")
            && appGlobalState.lastOpenedNodeId !== undefined
        readonly property bool loading: !organizationsModel.firstLoadAttemptFinished
            || (!d.cloudConnectionFailed
                && (organizationsModel.topLevelLoading
                    || currentRootLoading
                    || waitingForLastOpened))

        ColumnLayout
        {
            anchors.fill: parent
            anchors.topMargin: breadcrumb.visible ? 0 : (LayoutController.isExpanded ? 20 : 8)
            spacing: LayoutController.isExpanded ? 20 : 16

            Breadcrumb
            {
                id: breadcrumb

                readonly property bool canBeShown: !LayoutController.hasSidePanels
                    && rootIndex.parent !== NxGlobals.invalidModelIndex()

                Layout.fillWidth: true

                visible: false

                model:
                {
                    if (!canBeShown || !visible)
                        return []

                    const start = linearizationListModel.sourceRoot?.parent
                    if (!start || start === NxGlobals.invalidModelIndex())
                        return []

                    let data = []
                    for (let node = start; node && node.row !== -1; node = node.parent)
                    {
                        data.push({
                            name: accessor.getData(node, "display"),
                            nodeId: accessor.getData(node, "nodeId")
                        })
                    }

                    return data.reverse()
                }

                onItemClicked: (nodeId) => goBack(organizationsModel.indexFromNodeId(nodeId))

                onCanBeShownChanged:
                {
                    if (!canBeShown)
                        visible = false
                }

                Connections
                {
                    target: sessionsScreen.toolBar

                    function onClicked()
                    {
                        if (breadcrumb.canBeShown)
                            breadcrumb.visible = !breadcrumb.visible
                    }
                }
            }

            SearchEdit
            {
                id: searchField

                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20

                implicitHeight: 36
                placeholderText: qsTr("Search")
                visible: (!sessionsScreenContent.loading && siteList.count !== 0)
                    || text.length !== 0
            }

            Rectangle
            {
                id: systemTabs

                Layout.fillWidth: true
                Layout.preferredHeight: 48

                color: ColorTheme.colors.dark5
                z: 1
                visible: !sessionsScreen.searching
                    && !organizationsModel.topLevelLoading
                    && cloudUserProfileWatcher.isOrgUser
                    && (organizationsModel.hasChannelPartners || organizationsModel.hasOrganizations)

                Row
                {
                    id: systemTabsRow

                    spacing: 0
                    x: 20
                    y: 4

                    height: visible ? implicitHeight : 0

                    NavigationButton
                    {
                        id: partnersTabButton

                        text: qsTr("Partners") + (sessionsScreen.searching ? " (%1)".arg(siteList.partnerCount) : "")
                        visible: organizationsModel.hasChannelPartners
                        checked: sessionsScreen.selectedTab === OrganizationsModel.ChannelPartnersTab
                        onClicked: sessionsScreen.selectTabByUser(OrganizationsModel.ChannelPartnersTab)
                    }

                    NavigationButton
                    {
                        id: organizationsTabButton

                        text: qsTr("Organizations") + (sessionsScreen.searching ? " (%1)".arg(siteList.organizationCount) : "")
                        visible: organizationsModel.hasOrganizations
                        checked: sessionsScreen.selectedTab === OrganizationsModel.OrganizationsTab
                        onClicked: sessionsScreen.selectTabByUser(OrganizationsModel.OrganizationsTab)
                    }

                    NavigationButton
                    {
                        id: sitesTabButton

                        text: qsTr("Sites") + (sessionsScreen.searching ? " (%1)".arg(siteList.siteCount) : "")
                        checked: sessionsScreen.selectedTab === OrganizationsModel.SitesTab
                        onClicked: sessionsScreen.selectTabByUser(OrganizationsModel.SitesTab)
                    }
                }

                function updateSelectedTab()
                {
                    if (organizationsModel.topLevelLoading)
                        return

                    const savedTab = appGlobalState.lastSelectedOrgTab
                    if (savedTab !== -1)
                    {
                        const savedAvailable =
                            (savedTab === OrganizationsModel.ChannelPartnersTab
                                && organizationsModel.hasChannelPartners)
                            || (savedTab === OrganizationsModel.OrganizationsTab
                                && organizationsModel.hasOrganizations)
                            || (savedTab === OrganizationsModel.SitesTab)


                        if (savedAvailable)
                        {
                            sessionsScreen.selectedTab = savedTab
                            return
                        }
                    }

                    if (cloudUserProfileWatcher.isOrgUser)
                    {
                        if (organizationsModel.hasChannelPartners)
                        {
                            sessionsScreen.selectedTab = OrganizationsModel.ChannelPartnersTab
                            return
                        }
                        if (organizationsModel.hasOrganizations)
                        {
                            sessionsScreen.selectedTab = OrganizationsModel.OrganizationsTab
                            return
                        }
                    }

                    sessionsScreen.selectedTab = OrganizationsModel.SitesTab
                }

                Connections
                {
                    target: organizationsModel
                    function onTopLevelLoadingChanged() { systemTabs.updateSelectedTab() }
                    function onHasChannelPartnersChanged() { systemTabs.updateSelectedTab() }
                    function onHasOrganizationsChanged() { systemTabs.updateSelectedTab() }
                }

                Connections
                {
                    target: cloudUserProfileWatcher
                    function onIsOrgUserChanged() { systemTabs.updateSelectedTab() }
                }

                Connections
                {
                    target: sessionsScreen
                    function onRootTypeChanged() { systemTabs.updateSelectedTab() }
                }
            }

            HorizontalSlide
            {
                id: siteListContainer

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20

                visible: !loadingIndicator.visible

                SiteList
                {
                    id: siteList

                    anchors.fill: parent
                    visible: !loadingIndicator.visible
                    siteModel: linearizationListModel
                    hideOrgSystemsFromSites: cloudUserProfileWatcher.isOrgUser
                    currentTab: sessionsScreen.selectedTab
                    clip: true
                    showOnly:
                    {
                        // Inside an org or folder the content is already scoped by sourceRoot/
                        // currentRoot; tab-based type filtering must not apply here.
                        if (sessionsScreen.state === sessionsScreen.inPartnerOrOrgState)
                            return []

                        const onlySites = !organizationsModel.hasChannelPartners
                            && !organizationsModel.hasOrganizations

                        if (sessionsScreen.searching
                            || organizationsModel.topLevelLoading
                            || onlySites)
                        {
                            return []
                        }

                        if (currentTab === OrganizationsModel.ChannelPartnersTab)
                            return [OrganizationsModel.ChannelPartner]

                        if (currentTab === OrganizationsModel.OrganizationsTab)
                            return [OrganizationsModel.Organization]

                        return []
                    }

                    PropertyUpdateFilter on searchText
                    {
                        source: searchField.displayText
                        minimumIntervalMs: 250
                    }

                    onItemClicked: (nodeId, systemId) =>
                    {
                        if (!nodeId)
                        {
                            sessionsScreen.openSystem(organizationsModel.indexFromSystemId(systemId))
                            return
                        }

                        // Synchronize tree selection with right panel
                        if (nodeId)
                            navigationPanel.selectNodeById(nodeId)

                        const current = organizationsModel.indexFromNodeId(nodeId)
                        if (accessor.getData(current, "type") === OrganizationsModel.System)
                            sessionsScreen.openSystem(current)
                        else
                            goInto(organizationsModel.indexFromNodeId(nodeId))
                    }

                    onItemLogInClicked: (nodeId) => sessionsScreen.logInToOrganization(nodeId)
                }

                Placeholder
                {
                    id: emptyListPlaceholder
                    objectName: "emptyListPlaceholder"

                    visible: siteList.count == 0 && !loadingIndicator.visible

                    property bool isAdministrator: false

                    readonly property var textData:
                    {
                        const kNoSites = qsTr("No Sites")

                        if (sessionsScreen.searching)
                        {
                            return {
                                imageSource: "image://skin/64x64/Outline/notfound.svg?primary=light10",
                                text: qsTr("Nothing found"),
                                description: qsTr("Try changing the search parameters")
                            }
                        }
                        if ((sessionsScreen.state === "loggedIn"
                                && sessionsScreen.selectedTab === OrganizationsModel.OrganizationsTab
                                && cloudUserProfileWatcher.isOrgUser)
                            || (sessionsScreen.state === sessionsScreen.inPartnerOrOrgState
                                && rootType == OrganizationsModel.ChannelPartner))
                        {
                            return {
                                imageSource: "image://skin/64x64/Outline/no_organization.svg?primary=light10",
                                text: qsTr("No Organizations"),
                                description:
                                    qsTr("Create an organization in the Cloud Portal to access it here")
                            }
                        }
                        if (sessionsScreen.state === sessionsScreen.inPartnerOrOrgState
                            && rootType == OrganizationsModel.Organization)
                        {
                            if (accessor.getData(sessionsScreen.rootIndex, "isAccessDenied") ?? false)
                            {
                                return {
                                    imageSource: "image://skin/64x64/Outline/no_access.svg?primary=light10",
                                    text: qsTr("Access to Resources Denied"),
                                    description: qsTr("The resources in this organization are not "
                                        + "available to your permission group"),
                                }
                            }

                            return {
                                imageSource: "image://skin/64x64/Outline/nosite.svg?primary=light10",
                                text: kNoSites,
                                description: qsTr("Connect a site to the organization to access it here"),
                                buttonText: isAdministrator ? qsTr("How to connect?") : "",
                                buttonIconSource: "image://skin/24x24/Outline/cloud.svg?primary=dark1",
                                clickHandler: () => { cloudConnectionHelp.open() }
                            }
                        }
                        if (sessionsScreen.state === sessionsScreen.inPartnerOrOrgState
                            && rootType == OrganizationsModel.Folder)
                        {
                            return {
                                imageSource: "image://skin/64x64/Outline/openfolder.svg?primary=light10",
                                text: qsTr("Folder is empty"),
                                description: ""
                            }
                        }
                        if (sessionsScreen.state === "loggedOut")
                        {
                            return {
                                imageSource: "image://skin/64x64/Outline/nosite.svg?primary=light10",
                                text: kNoSites,
                                description: qsTr("No accessible sites were found. " +
                                    "Log in into the cloud account or connect to a local server"),
                                buttonText: qsTr("Log In"),
                                buttonIconSource: "image://skin/24x24/Outline/cloud.svg?primary=dark1",
                                clickHandler: () => { Workflow.openCloudLoginScreen() }
                            }
                        }

                        return {
                            imageSource: "image://skin/64x64/Outline/nosite.svg?primary=light10",
                            text: kNoSites,
                            description: qsTr("No accessible sites were found. " +
                                "Request access to existing sites or connect to a local server"),
                        }
                    }

                    anchors.centerIn: parent
                    imageSource: textData.imageSource
                    text: textData.text
                    description: textData.description
                    buttonText: textData.buttonText || ""
                    buttonIcon.source: textData.buttonIconSource || ""
                    onButtonClicked: textData.clickHandler()
                }

                IconButton
                {
                    id: customConnectionButton

                    visible: localSitesVisible && !searching && !organizationsModel.topLevelLoading

                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    anchors.bottomMargin: 20
                    anchors.rightMargin: 20

                    icon.source: "image://skin/24x24/Outline/plus.svg?primary=dark1"
                    icon.width: 24
                    icon.height: 24
                    padding: 16

                    TapHandler
                    {
                        onTapped: siteConnectionSheet.connectToSite()
                    }

                    background: Rectangle
                    {
                        color: ColorTheme.colors.light10
                        radius: 16
                    }
                }
            }
        }

        Skeleton
        {
            id: loadingIndicator

            anchors.fill: parent
            visible: sessionsScreenContent.loading && !d.cloudConnectionFailed

            readonly property bool topTabsVisible: sessionsScreen.state !== sessionsScreen.inPartnerOrOrgState

            Row
            {
                id: systemTabsRowSkeleton

                visible: loadingIndicator.topTabsVisible
                x: 20
                y: 4
                spacing: 4

                Repeater
                {
                    model: 2

                    delegate: MaskItem
                    {
                        width: 120
                        height: 40
                    }
                }
            }

            Flow
            {
                id: siteListSkeleton

                readonly property int kItemHeight: 116

                anchors.fill: parent
                topPadding: loadingIndicator.topTabsVisible ? 64 : 16
                leftPadding: 20
                spacing: siteList.spacing

                Repeater
                {
                    // Fill the whole area with placeholders, whatever the layout is.
                    model: siteList.cellsInRow * Math.ceil(
                        (siteListSkeleton.height - siteListSkeleton.topPadding)
                            / (siteListSkeleton.kItemHeight + siteListSkeleton.spacing))

                    delegate: MaskItem
                    {
                        width: siteList.cellWidth
                        height: siteListSkeleton.kItemHeight
                    }
                }
            }
        }
    }

    CloudConnectionHelpSheet
    {
        id: cloudConnectionHelp
    }

    SiteConnectionSheet
    {
        id: siteConnectionSheet
    }

    Component.onCompleted:
    {
        resetSearch()
        // Restore the last user-selected tab and the page within it after the screen is
        // recreated (e.g. on disconnect), covering the case where the organizations model is
        // already loaded and emits no signal.
        systemTabs.updateSelectedTab()
        restoreLastOpenedLocation()
    }

    Connections
    {
        target: organizationsModel

        function onFullTreeLoaded() { sessionsScreen.restoreLastOpenedLocation() }
    }

    Connections
    {
        target: windowContext.sessionManager

        function onSessionStoppedManually() { sessionsScreen.restoreLastOpenedLocation() }

        function onSessionStoppedOnAccessLost()
        {
            Workflow.showBanner(qsTr("Failed to access site"), Banner.Error)
        }
    }

    QtObject
    {
        id: d

        property var listPosition: new Map()
        readonly property var kRootId: NxGlobals.uuid("")
        readonly property bool cloudConnectionFailed:
            appContext.cloudStatusWatcher.status === CloudStatusWatcher.Offline
                && appContext.cloudStatusWatcher.error !== CloudStatusWatcher.NoError
    }

    Connections
    {
        target: accessor
        function updateVisibility()
        {
            const isCurrentRootInvalid =
                sessionsScreen.rootIndex === NxGlobals.invalidModelIndex()
                || NxGlobals.fromPersistent(sessionsScreen.rootIndex)
                    === NxGlobals.invalidModelIndex()

            sessionsScreenContent.currentRootLoading =
                !isCurrentRootInvalid
                && accessor.getData(sessionsScreen.rootIndex, "isLoading")

            emptyListPlaceholder.isAdministrator = Qt.binding(
                () => sessionsScreen.rootIndex !== NxGlobals.invalidModelIndex()
                    && accessor.getData(sessionsScreen.rootIndex, "isAdministrator"))

            if (isCurrentRootInvalid)
            {
                sessionsScreen.rootType = undefined

                // IMPORTANT:
                // This property is used by many bindings and state conditions.
                // Re-assigning it, even with the same value, forces synchronous
                // re-evaluation of those bindings and may be expensive.
                // During model population `updateVisibility()` is triggered very
                // frequently (e.g. on rowsInserted), so we must avoid redundant
                // assignments to prevent UI stalls.
                if (sessionsScreen.rootIndex !== NxGlobals.invalidModelIndex())
                    sessionsScreen.rootIndex = NxGlobals.invalidModelIndex()

                linearizationListModel.resetSourceRoot()
                siteList.currentRoot = linearizationListModel.sourceRoot

                d.listPosition.clear()
            }
        }
        function onDataChanged() { updateVisibility() }
        function onRowsInserted() { updateVisibility() }
        function onRowsRemoved() { updateVisibility() }
    }

    Connections
    {
        target: organizationsModel

        function onChannelPartnerLost(index)
        {
            if (organizationsModel.isPartOf(sessionsScreen.rootIndex, index))
                Workflow.showBanner(qsTr("Failed to access channel partner"), Banner.Error)
        }

        function onOrganizationLost(index)
        {
            if (organizationsModel.isPartOf(sessionsScreen.rootIndex, index))
                Workflow.showBanner(qsTr("Failed to access organization"), Banner.Error)
        }
    }

    Connections
    {
        target: siteList

        function onSearchTextChanged()
        {
            if (sessionsScreen.state !== sessionsScreen.inPartnerOrOrgState)
                return

            const sourceRoot = sessionsScreen.searching
                ? NxGlobals.invalidModelIndex()
                : sessionsScreen.rootIndex

            linearizationListModel.sourceRoot = sourceRoot
            siteList.currentRoot = sessionsScreen.rootIndex
        }
    }

    function goInto(newIndex, animate = true)
    {
        endSearch()

        const currentId = accessor.getData(siteList.currentRoot, "nodeId") ?? d.kRootId
        d.listPosition.set(currentId, siteList.contentY)

        const rootType = accessor.getData(newIndex, "type")

        if (rootType === OrganizationsModel.System)
        {
            openSystem(newIndex)
            return
        }

        newIndex = NxGlobals.toPersistent(newIndex)

        // Synchronize tree selection when navigating into a node
        const nodeId = accessor.getData(newIndex, "nodeId")
        if (nodeId)
            navigationPanel.selectNodeById(nodeId)

        const update = () =>
            {
                linearizationListModel.sourceRoot = newIndex
                sessionsScreen.rootIndex = newIndex
                sessionsScreen.rootType = rootType
                siteList.currentRoot = newIndex
            }

        if (animate)
            siteListContainer.slideLeft(update)
        else
            update()
    }

    function goBack(index)
    {
        if (searchField.displayText)
        {
            endSearch()
            return
        }

        if (index === sessionsScreen.rootIndex)
            return

        siteListContainer.slideRight(() =>
        {
            const newIndex = index ||
                linearizationListModel.sourceRoot && linearizationListModel.sourceRoot.parent

            const currentId = accessor.getData(siteList.currentRoot, "nodeId") ?? d.kRootId
            d.listPosition.delete(currentId)

            if (newIndex.row === -1)
            {
                if (sessionsScreen.rootType === OrganizationsModel.ChannelPartner)
                    selectTabByUser(OrganizationsModel.ChannelPartnersTab)
                else if (sessionsScreen.rootType === OrganizationsModel.Organization)
                    selectTabByUser(OrganizationsModel.OrganizationsTab)
                else
                    selectTabByUser(OrganizationsModel.SitesTab)

                sessionsScreen.rootIndex = newIndex
                sessionsScreen.rootType = accessor.getData(newIndex, "type")
                linearizationListModel.resetSourceRoot()
                siteList.currentRoot = linearizationListModel.sourceRoot
            }
            else
            {
                sessionsScreen.rootIndex = NxGlobals.toPersistent(newIndex)
                sessionsScreen.rootType = accessor.getData(newIndex, "type")
                linearizationListModel.sourceRoot = newIndex
                siteList.currentRoot = newIndex
            }
            const newId = accessor.getData(newIndex, "nodeId") ?? d.kRootId
            if (newId)
                navigationPanel.selectNodeById(newId)

            siteList.contentY = d.listPosition.get(newId) ?? 0
        })
    }

    function startSearch()
    {
        if (searchField.displayText)
            return

        siteList.currentRoot = linearizationListModel.sourceRoot
        linearizationListModel.sourceRoot = Qt.binding(
            () => searching ? NxGlobals.invalidModelIndex() : siteList.currentRoot)
        searchField.visible = true
        searchField.forceActiveFocus()
    }

    function endSearch()
    {
        if (!searchField.displayText)
            return

        if (state === inPartnerOrOrgState)
        {
            linearizationListModel.sourceRoot = sessionsScreen.rootIndex
            siteList.currentRoot = sessionsScreen.rootIndex
        }

        searchField.clear()
        searchField.resetFocus()
        siteList.positionViewAtBeginning()
    }

    function resetSearch()
    {
        searchField.clear()
    }

    function selectTabByUser(tab)
    {
        selectedTab = tab
        appGlobalState.lastSelectedOrgTab = tab
    }

    // Return to the page within the current tab (folder / organization / partner) that contained
    // the last opened site or organization, and scroll the list to bring it back into view, so
    // coming back from a session lands where the user left. Idempotent: a no-op unless we are at
    // the top level and a last opened item is pending.
    function restoreLastOpenedLocation()
    {
        if (sessionsScreen.rootIndex !== NxGlobals.invalidModelIndex())
            return

        const pendingSystemId = appGlobalState.lastOpenedSystemId

        if (appGlobalState.lastOpenedNodeId === NxGlobals.uuid("")
            || appGlobalState.lastOpenedNodeId === undefined)
        {
            // Sites tab items have no node id and need no page navigation; only the scroll
            // position is restored.
            if (pendingSystemId)
            {
                appGlobalState.lastOpenedSystemId = ""
                siteList.positionAtSite(pendingSystemId)
            }

            return
        }

        const nodeIndex = organizationsModel.indexFromNodeId(appGlobalState.lastOpenedNodeId)
        if (nodeIndex !== NxGlobals.invalidModelIndex())
        {
            appGlobalState.lastOpenedNodeId = NxGlobals.uuid("")
            appGlobalState.lastOpenedSystemId = ""

            // A top level organization is on its tab, not on a page. Other users have no tabs:
            // selecting one would hide their sites.
            const isTopLevelOrganization = nodeIndex.parent === NxGlobals.invalidModelIndex()
                && accessor.getData(nodeIndex, "type") === OrganizationsModel.Organization

            if (!isTopLevelOrganization)
                goInto(nodeIndex.parent, /*animate*/ false)
            else if (cloudUserProfileWatcher.isOrgUser)
                selectTabByUser(OrganizationsModel.OrganizationsTab)

            siteList.positionAtSite(pendingSystemId)
        }
        else if (organizationsModel.firstLoadAttemptFinished)
        {
            // The tree has finished loading but the item is gone. Clear the marker so the loading
            // skeleton (waitingForLastOpened) does not persist.
            appGlobalState.lastOpenedNodeId = NxGlobals.uuid("")
            appGlobalState.lastOpenedSystemId = ""
        }
        // Otherwise the tree is still loading; onFullTreeLoaded() will retry the restore.
    }

    function logInToOrganization(nodeId)
    {
        const current = organizationsModel.indexFromNodeId(nodeId)
        const previousNodeId = appGlobalState.lastOpenedNodeId
        const previousSystemId = appGlobalState.lastOpenedSystemId

        // Disconnect returns to the page with the organization, like it does for a site. Set
        // before the log in, which replaces this screen.
        appGlobalState.lastOpenedNodeId = nodeId
        appGlobalState.lastOpenedSystemId = accessor.getData(current, "systemId") ?? ""

        const name = accessor.getData(current, "display") ?? ""
        if (!windowContext.organizationSessionManager.logIn(nodeId, name))
        {
            appGlobalState.lastOpenedNodeId = previousNodeId
            appGlobalState.lastOpenedSystemId = previousSystemId
        }
    }

    function openSystem(current)
    {
        appGlobalState.lastOpenedNodeId = accessor.getData(current, "nodeId")
        appGlobalState.lastOpenedSystemId = accessor.getData(current, "systemId") ?? ""
        const isFactory = accessor.getData(current, "isFactorySystem")
        if (isFactory)
        {
            Workflow.openStandardDialog("", UiMessages.factorySystemErrorText())
            return
        }

        const systemName = accessor.getData(current, "display")

        const isCompatible = accessor.getData(current, "isCompatibleToMobileClient")
        if (!isCompatible)
        {
            const wrongCustomization = accessor.getData(current, "wrongCustomization")
            if (wrongCustomization)
            {
                const incompatibleServerErrorText = UiMessages.incompatibleServerErrorText()
                Workflow.openSessionsScreenWithWarning(systemName, incompatibleServerErrorText)
            }
            else
            {
                const tooOldErrorText = UiMessages.tooOldServerErrorText()
                Workflow.openSessionsScreenWithWarning(systemName, tooOldErrorText)
            }

            return
        }

        const systemId = accessor.getData(current, "systemId")
        const isCloudSystem = accessor.getData(current, "isCloudSystem")

        if (!isCloudSystem)
        {
            const localId = accessor.getData(current, "localId")
                siteConnectionSheet.connectToSite(systemName, systemId, localId)
        }
        else if (!siteConnectionSheet.hostsModel.isEmpty)
        {
            const isAccessible = !accessor.getData(current, "isSaasSuspended")
                && !accessor.getData(current, "isSaasShutDown")

            if (isAccessible)
            {
                windowContext.sessionManager.startCloudSession(systemId, systemName)
            }
            else
            {
                appGlobalState.lastOpenedNodeId = NxGlobals.uuid("")
                appGlobalState.lastOpenedSystemId = ""
                Workflow.openSitePlaceholderScreen(systemName)
            }
        }
    }
}
