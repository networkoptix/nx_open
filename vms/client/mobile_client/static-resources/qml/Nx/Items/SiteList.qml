// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Nx.Core
import Nx.Controls
import Nx.Models
import Nx.Items
import Nx.Ui

import nx.vms.client.core

ListView
{
    id: siteList

    property alias siteModel: filterModel.sourceModel
    property alias hideOrgSystemsFromSites: filterModel.hideOrgSystemsFromSites
    property alias showOnly: filterModel.showOnly
    readonly property alias partnerCount: filterModel.partnerCount
    readonly property alias organizationCount: filterModel.organizationCount
    readonly property alias siteCount: filterModel.siteCount

    property alias currentRoot: filterModel.currentRoot
    property alias currentTab: filterModel.currentTab

    property var organizationsModel: siteModel.sourceModel

    signal itemClicked(var nodeId, string systemId)
    signal itemEditClicked(var nodeId, string systemId)
    signal itemLogInClicked(var nodeId)

    spacing: cellsInRow == 1 ? 8 : 12

    readonly property real horizontalSpacing: 12
    readonly property real maxCellWidth: 488 + horizontalSpacing
    property int cellsInRow: Math.max(1, Math.ceil(width / maxCellWidth))
    property real cellWidth: (
        width - leftMargin - rightMargin - (cellsInRow - 1) * horizontalSpacing) / cellsInRow

    model: SectionColumnModel
    {
        columns: siteList.cellsInRow
        sourceModel: OrganizationsFilterModel
        {
            id: filterModel
        }
        sectionProperty: "section"
    }

    header: Item
    {
        id: headerItem

        onHeightChanged:
        {
            // Workaround for ListView not properly updating on header size change - if we are
            // roughly near the start of the list and header size changes - just force the header
            // to be fully visible.
            if (siteList.contentY < 200) //< ~ Tile height+section height+some spacing
                siteList.positionViewAtBeginning()
        }

        width: parent.width
        height: 0

        states:
        [
            State
            {
                name: "showButton"
                when: appContext.cloudStatusWatcher.status === CloudStatusWatcher.LoggedOut
                    && siteList.count != 0
                    && siteList.currentTab === OrganizationsModel.SitesTab
                    && !siteList.searchText

                PropertyChanges
                {
                    cloudColumn.visible: true
                    headerItem.height: cloudColumn.height
                }
            },
            State
            {
                name: "hidden"
                when: siteList.currentTab !== OrganizationsModel.SitesTab
                    || !!siteList.searchText
                    || (siteList.count != 0 && (siteList.itemAtIndex(0)?.isCloudSystem || false))

                PropertyChanges
                {
                    cloudColumn.visible: false
                    headerItem.height: 0
                }
            },
            State
            {
                name: "loading"
                when: appContext.cloudStatusWatcher.status === CloudStatusWatcher.Offline
                    && siteList.currentTab === OrganizationsModel.SitesTab
                    && (siteList.count != 0 && !siteList.itemAtIndex(0)?.isCloudSystem)
                    && !siteList.searchText

                PropertyChanges
                {
                    cloudColumn.visible: true
                    headerItem.height: cloudColumn.height
                }
            }
        ]

        ColumnLayout
        {
            id: cloudColumn
            spacing: 12
            visible: false
            width: parent.width

            Text
            {
                id: cloudText

                Layout.fillWidth: true

                color: ColorTheme.colors.light16
                text: qsTr("Cloud")
                font.pixelSize: 14
                horizontalAlignment: Text.AlignLeft
                elide: Text.ElideMiddle
            }

            Button
            {
                id: cloudButton

                visible: headerItem.state == "showButton"

                Layout.fillWidth: !LayoutController.isExpanded
                Layout.preferredWidth: siteList.cellWidth
                Layout.preferredHeight: LayoutController.isExpanded ? 116 : 44

                color: LayoutController.isExpanded
                    ? ColorTheme.colors.dark8
                    : ColorTheme.colors.brand_core
                textColor: LayoutController.isExpanded
                    ? ColorTheme.colors.brand_core
                    : ColorTheme.colors.dark1
                leftPadding: 0
                rightPadding: 0
                padding: 0

                icon.source: "image://skin/32x32/Outline/cloud.svg?primary=brand_core"
                icon.width: 32
                icon.height: 32

                display: LayoutController.isExpanded
                    ? AbstractButton.TextUnderIcon
                    : AbstractButton.TextOnly

                text: LayoutController.isExpanded ? qsTr("Log In to Cloud") : qsTr("Log In")

                onClicked: Workflow.openCloudLoginScreen()
            }

            Skeleton
            {
                visible: headerItem.state == "loading"

                Layout.fillWidth: true
                Layout.preferredHeight: 116

                component MaskItem: Rectangle
                {
                    radius: 8
                    color: "white"
                    antialiasing: false
                }

                MaskItem
                {
                    width: parent.width
                    height: 116
                }
            }
        }
    }

    footer: Item
    {
        width: parent.width
        height: LayoutController.isExpanded ? 20 : 16
    }

    property string searchText: ""
    onSearchTextChanged:
    {
        // For text highlight.
        siteList.currentSearchRegExp = searchText
            ? new RegExp(`(${NxGlobals.makeSearchRegExpNoAnchors(searchText)})`, 'i')
            : ""

        filterModel.setFilterRegularExpression(siteList.currentSearchRegExp)
        if (!searchText.length)
            positionViewAtBeginning()
    }

    property var currentSearchRegExp: null
    readonly property color highlightColor: ColorTheme.colors.yellow_d1

    function highlightMatchingText(text)
    {
        if (currentSearchRegExp)
            return NxGlobals.highlightMatch(text, currentSearchRegExp, highlightColor)

        return NxGlobals.toHtmlEscaped(text)
    }

    function positionAtSite(systemId)
    {
        positioner.pendingSystemId = systemId ?? ""
        Qt.callLater(positioner.tryPosition)
    }

    readonly property var currentRootType: siteList.currentRoot
        ? organizationsAccessor.getData(siteList.currentRoot, "type")
        : undefined

    readonly property bool showSections: currentSearchRegExp
        || siteList.currentTab == OrganizationsModel.SitesTab
        || currentRootType === OrganizationsModel.Organization
        || currentRootType === OrganizationsModel.Folder

    section.property: "section"
    section.criteria: ViewSection.FullString
    section.delegate: ColumnLayout
    {
        id: sectionItem

        // We cannot bind `visible` directly to `showSections` because ListView manages the
        // `visible` property of section delegates internally, which breaks any QML binding set on
        // it. Instead, we hide sections by returning empty sectionTextParts, which causes all
        // child items to collapse via their own `visible: text` bindings, resulting in
        // implicitHeight == 0.
        readonly property var sectionTextParts: siteList.showSections ? section.split("\n") : []

        readonly property string sectionTitle: sectionTextParts.length > 1
            ? sectionTextParts[0]
            : ""
        readonly property string sectionDescription: sectionTextParts.length > 1
            ? sectionTextParts[1]
            : (sectionTextParts[0] ?? "")

        readonly property string placeholderDescription: sectionTextParts.length > 2
            ? sectionTextParts[2]
            : ""

        readonly property bool isFirstSection: y === 0
        readonly property bool headerVisible: siteList.headerItem?.height

        width: parent.width
        spacing: 12

        Placeholder
        {
            id: noResultsPlaceholder

            visible: placeholderDescription
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 16
            Layout.bottomMargin: 28

            imageSource: "image://skin/64x64/Outline/notfound.svg?primary=light10"
            text: qsTr("Nothing Found")
            description: qsTr("Try changing the search parameters")
        }

        Text
        {
            id: titleText

            Layout.topMargin: sectionItem.isFirstSection && !sectionItem.headerVisible ? 0 : 24
            Layout.fillWidth: true

            color: ColorTheme.colors.light4
            text: sectionTitle
            visible: text
            font.pixelSize: 16
            font.weight: Font.Medium
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideMiddle
        }

        Text
        {
            id: descriptionText

            visible: text
            Layout.topMargin: sectionTitle
                ? 0
                : (sectionItem.isFirstSection && !sectionItem.headerVisible
                   ? 0
                   : (siteList.cellsInRow == 1 ? 16 : 24))
            Layout.bottomMargin: 12
            Layout.fillWidth: true

            color: ColorTheme.colors.light16
            text: sectionDescription
            font.pixelSize: 14
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideMiddle
        }
    }

    delegate: Row
    {
        id: listItem

        spacing: siteList.horizontalSpacing
        property var rowData: model.data

        readonly property bool isCloudSystem: rowData.length > 0
            && (rowData[0].isCloudSystem ?? false)

        Repeater
        {
            model: rowData

            delegate: SiteListItem
            {
                readonly property bool canLogIn:
                    modelData.type === OrganizationsModel.Organization
                    && appContext.settings.useLogInToOrganizationFeature
                    && modelData.canLogInToOrg

                width: siteList.cellWidth

                type: modelData.type
                title: highlightMatchingText(modelData.display)
                text: highlightMatchingText(modelData.display)
                counter: modelData.systemCount >= 0 ? modelData.systemCount : -1

                systemId: modelData.systemId
                localId: modelData.localId || ""
                cloudSystem: modelData.isCloudSystem || false
                factorySystem: modelData.isFactorySystem || false
                needDigestCloudPassword: !modelData.isOauthSupported
                    && !appContext.credentialsHelper.hasDigestCloudPassword
                isSaas: !modelData.isSaasUninitialized
                    && (organizationsModel.channelPartner != NxGlobals.uuid(""))
                saasSuspended: modelData.isSaasSuspended ?? false
                saasShutDown: modelData.isSaasShutDown ?? false
                isFromSites: modelData.isFromSites ?? false
                ownerDescription: cloudSystem ? (modelData.ownerDescription ?? "") : ""
                running: modelData.isOnline || false
                pending: modelData.isPending || false
                reachable: modelData.isReachable || false
                compatible: (modelData.isCompatibleToMobileClient || modelData.isFactorySystem) || false
                wrongCustomization: modelData.wrongCustomization ? modelData.wrongCustomization : false
                invalidVersion: modelData.wrongVersion ? modelData.wrongVersion.toString() : ""
                editEnabled: modelData.type == OrganizationsModel.System && !cloudSystem
                menu: canLogIn ? organizationMenu : null

                onClicked:
                {
                    // The structure of such an organization is opened from its menu.
                    if (canLogIn)
                        siteList.itemLogInClicked(modelData.nodeId)
                    else
                        siteList.itemClicked(modelData.nodeId, modelData.systemId)
                }

                onEditClicked: siteList.itemEditClicked(modelData.nodeId, modelData.systemId)

                OrganizationMenu
                {
                    id: organizationMenu

                    name: modelData.display

                    onStructureClicked: siteList.itemClicked(modelData.nodeId, modelData.systemId)
                    onLogInClicked: siteList.itemLogInClicked(modelData.nodeId)
                }
            }
        }
    }

    ModelDataAccessor
    {
        id: organizationsAccessor

        model: siteList.organizationsModel
    }

    NxObject
    {
        id: positioner

        property string pendingSystemId: ""

        function tryPosition()
        {
            if (!pendingSystemId)
                return

            if (siteList.height <= 0)
                return //< Not laid out yet; the request waits for onHeightChanged.

            for (let row = 0; row < rowAccessor.count; ++row)
            {
                const cells = rowAccessor.getData(row, "data") ?? []
                if (cells.some(cell => cell.systemId === pendingSystemId))
                {
                    siteList.positionViewAtIndex(row, ListView.Center)
                    break
                }
            }

            pendingSystemId = ""
        }

        ModelDataAccessor
        {
            id: rowAccessor

            model: siteList.model
        }

        Connections
        {
            target: siteList

            function onHeightChanged() { Qt.callLater(positioner.tryPosition) }
        }
    }

    highlightMoveDuration: 0

    focus: false
}
