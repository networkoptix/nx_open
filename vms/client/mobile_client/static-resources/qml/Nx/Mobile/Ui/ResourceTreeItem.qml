// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Nx.Core
import Nx.Controls
import Nx.Items
import Nx.Core.Controls
import Nx.Mobile
import Nx.Mobile.Controls
import Nx.Mobile.Ui
import Nx.Ui

import nx.vms.client.core
import nx.vms.client.mobile

Item
{
    id: control

    property BaseResourceTreeModel treeModel
    property bool searchVisible: true

    // The resource shown by the screen, it is highlighted in the tree.
    property QtObject currentResource: null

    // The tree is not loaded yet, a placeholder is shown instead of it.
    property bool loading: false

    // Placeholder of the loaded tree which is empty without a search; none if the text is empty.
    property string emptyTreeImageSource: ""
    property string emptyTreeText: ""
    property string emptyTreeDescription: ""

    // Depth to which the tree is expanded when it is shown first. The path to the current
    // resource is expanded anyway.
    property int defaultExpandDepth: 1

    property bool pendingDefaultExpand: true
    property bool isFiltering: false
    readonly property bool isTreeEmpty: treeView.rows === 0

    signal layoutSelected(var layoutResource)
    signal cameraSelected(var cameraResource)

    function cancelSearch()
    {
        searchEdit.clear()

        if (control.visible)
            treeView.forceActiveFocus()
    }

    // The view shows the tree model through the search and the view adapter models.

    function toTreeModelIndex(viewIndex)
    {
        return searchModel.mapToSource(viewModel.mapToSource(viewIndex))
    }

    function toViewIndex(treeModelIndex)
    {
        return viewModel.mapFromSource(searchModel.mapFromSource(treeModelIndex))
    }

    function expandDefaultIfPending()
    {
        if (!control.pendingDefaultExpand || !control.treeModel)
            return

        treeView.expandDefault()
        control.pendingDefaultExpand = false
    }

    // The model is created by the user of the item, so it may get its contents before the
    // connection to it is made.
    Component.onCompleted: control.expandDefaultIfPending()

    ColumnLayout
    {
        anchors.fill: parent
        anchors.topMargin: LayoutController.hasSidePanels ? 0 : 20
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        spacing: 4

        SearchEdit
        {
            id: searchEdit

            Layout.fillWidth: true
            Layout.preferredHeight: 36

            visible: control.searchVisible

            readonly property string text: searchEdit.displayText.trim()

            onTextChanged:
            {
                if (text.length !== 0)
                {
                    if (!isFiltering)
                    {
                        treeView.saveExpandedState()
                        isFiltering = true
                    }
                    searchModel.filterRegularExpression
                        = new RegExp(`(${NxGlobals.makeSearchRegExpNoAnchors(text)})`, 'i')
                    Qt.callLater(treeView.expandAll)
                }
                else
                {
                    searchModel.filterRegularExpression = new RegExp()
                    isFiltering = false
                    Qt.callLater(treeView.restoreExpandedState)
                }
            }

            onAccepted:
            {
                if (isFiltering)
                    treeView.expandAll()
            }
        }

        Item
        {
            id: emptyTreePlaceholder

            Layout.fillWidth: true
            Layout.fillHeight: true

            visible: isTreeEmpty && !control.loading
                && (control.isFiltering || !!control.emptyTreeText)

            Placeholder
            {
                id: emptyTreePlaceholderContent

                anchors.verticalCenter: parent.verticalCenter
                anchors.horizontalCenter: parent.horizontalCenter

                // An empty tree without a search is not a result of a search.
                imageSource: control.isFiltering
                    ? "image://skin/64x64/Outline/notfound.svg?primary=light10"
                    : control.emptyTreeImageSource
                text: control.isFiltering ? qsTr("Nothing Found") : control.emptyTreeText
                description: control.isFiltering ? "" : control.emptyTreeDescription
            }
        }

        // The Skeleton animates even while hidden, so it is created only while it is shown.
        Loader
        {
            id: loadingPlaceholder

            Layout.fillWidth: true
            Layout.fillHeight: true

            active: control.loading
            visible: control.loading

            sourceComponent: Skeleton
            {
                id: skeleton

                Column
                {
                    id: loadingRows

                    readonly property int kRowHeight: 40

                    width: parent.width
                    topPadding: scrollView.topPadding
                    spacing: treeView.rowSpacing

                    Repeater
                    {
                        // Fill the whole area, whatever its height is.
                        model: Math.ceil(skeleton.height
                            / (loadingRows.kRowHeight + loadingRows.spacing))

                        delegate: MaskItem
                        {
                            width: loadingRows.width
                            height: loadingRows.kRowHeight
                        }
                    }
                }
            }
        }

        ScrollView
        {
            id: scrollView

            Layout.fillWidth: true
            Layout.fillHeight: true

            topPadding: 8

            visible: !isTreeEmpty && !control.loading

            TreeView
            {
                id: treeView

                property real maxDelegateWidth: 0

                function reportDelegateWidth(delegateWidth)
                {
                    if (delegateWidth > maxDelegateWidth)
                    {
                        maxDelegateWidth = delegateWidth
                        Qt.callLater(forceLayout)
                    }
                }

                function resetColumnWidths()
                {
                    maxDelegateWidth = 0
                    Qt.callLater(forceLayout)
                }

                width: parent.width
                clip: true
                rowSpacing: 4
                model: viewModel

                columnWidthProvider: (column) =>
                    Math.max(implicitColumnWidth(column), maxDelegateWidth, width)

                onWidthChanged: resetColumnWidths()

                // Source model indexes to which the view was expanded on the most recent
                // saveExpandedState() call.
                property var storedExpandedState: []
                property var navigateToIndex

                delegate: ResourceTreeDelegate
                {
                    id: delegateItem

                    currentResource: control.currentResource

                    highlightRegExp:
                    {
                        if (control.isFiltering)
                            return searchModel.filterRegularExpression
                    }

                    onImplicitWidthChanged: treeView.reportDelegateWidth(implicitWidth)
                    Component.onCompleted: treeView.reportDelegateWidth(implicitWidth)

                    TapHandler
                    {
                        acceptedButtons: Qt.LeftButton
                        gesturePolicy: TapHandler.ReleaseWithinBounds
                        onTapped:
                        {
                            if (control.isFiltering
                                && (delegateItem.isFolder || delegateItem.isMultisensorGroup))
                            {
                                treeView.navigateToIndex = NxGlobals.toPersistent(
                                    control.toTreeModelIndex(treeView.index(row, 0)))
                                cancelSearch()
                            }

                            if (hasChildren)
                            {
                                treeView.toggleExpanded(row)
                                treeView.resetColumnWidths()
                            }
                            else if (delegateItem.isCamera)
                                control.cameraSelected(resource)
                            else if (delegateItem.isLayout || delegateItem.isAllDevices)
                                control.layoutSelected(delegateItem.isAllDevices ? null : resource)
                        }
                    }
                }

                function saveExpandedState()
                {
                    storedExpandedState.length = 0
                    for (let row = 0; row < rows; ++row)
                    {
                        storedExpandedState.push(NxGlobals.toPersistent(
                            control.toTreeModelIndex(treeView.index(row, 0))))
                    }
                }

                function restoreExpandedState()
                {
                    if (storedExpandedState.length !== 0)
                    {
                        collapseRecursively(-1) //< Collapse tree recursively.
                        storedExpandedState.forEach(index =>
                            expandToIndex(control.toViewIndex(NxGlobals.fromPersistent(index))))
                        storedExpandedState.length = 0
                    }
                    if (navigateToIndex)
                    {
                        const index = control.toViewIndex(NxGlobals.fromPersistent(navigateToIndex))

                        expandToIndex(index)
                        const indexRow = rowAtIndex(index)
                        if (!isExpanded(indexRow))
                            toggleExpanded(indexRow)

                        forceLayout()

                        const lastChildIndex = viewModel.index(
                            viewModel.rowCount(index) - 1, 0, index)
                        positionViewAtIndex(lastChildIndex, TreeView.Visible)

                        navigateToIndex = undefined
                    }

                    resetColumnWidths()
                }

                function expandAll()
                {
                    expandRecursively(-1, -1)
                    resetColumnWidths()
                }

                function expandDefault()
                {
                    collapseRecursively(-1) //< Collapse tree recursively.
                    if (control.defaultExpandDepth > 0)
                        expandRecursively(-1, control.defaultExpandDepth)
                    if (control.currentResource && control.treeModel)
                    {
                        expandToIndex(control.toViewIndex(
                            control.treeModel.resourceIndex(control.currentResource)))
                    }

                    resetColumnWidths()
                }
            }
        }
    }

    Connections
    {
        target: control.treeModel

        function onRootEntityUpdated()
        {
            control.expandDefaultIfPending()
        }

        function onModelReset()
        {
            control.pendingDefaultExpand = true
        }
    }

    ResourceTreeSearchModel
    {
        id: searchModel
        sourceModel: control.treeModel
    }

    TreeViewModelAdapter
    {
        id: viewModel
        sourceModel: searchModel
    }
}
