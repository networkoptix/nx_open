// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Controls
import Nx.Mobile.Controls
import Nx.Models

import nx.vms.client.core

OptionSelector
{
    id: control

    property var organizationsModel: null
    property var rootIndex: NxGlobals.invalidModelIndex()
    property var enabledSystemIds: []

    descriptionText: qsTr("Sites")
    unselectedValue: []
    unselectedTextValue: qsTr("Any Site")

    valueToTextFunc: (value) =>
    {
        if (!value || value.length === 0)
            return control.unselectedTextValue

        if (value.length === 1)
            return d.siteName(value[0]) || d.siteCountText(1)

        return d.siteCountText(value.length)
    }

    screenDelegate: Item
    {
        id: content

        property SearchEdit searchEdit
        property var selectedIds: []

        property real viewportHeight: 0

        readonly property string searchText: searchEdit?.displayText.trim() ?? ""
        readonly property bool searching: searchText.length > 0
        readonly property var searchRegExp: searching
            ? new RegExp(`(${NxGlobals.makeSearchRegExpNoAnchors(searchText)})`, "i")
            : new RegExp()

        implicitHeight: viewportHeight

        function setValue(value)
        {
            selectedIds = value ?? []
        }

        function apply()
        {
            control.value = selectedIds.filter(id => control.enabledSystemIds.includes(id))
        }

        function clear()
        {
            selectedIds = []
        }

        Binding
        {
            target: content.searchEdit
            property: "visible"
            value: true
        }

        Binding
        {
            target: control
            property: "intermediateValue"
            value: content.selectedIds
        }

        TreeView
        {
            id: tree

            anchors.fill: parent

            rowSpacing: 4
            columnWidthProvider: () => width

            model: content.searching ? filterModel : control.organizationsModel
            rootIndex: content.searching ? NxGlobals.invalidModelIndex() : control.rootIndex

            delegate: FeedSiteTreeDelegate
            {
                // A reused delegate gets its new row before its new roles, so `nodeType` may be
                // stale: the index of the search model must not reach the organizations model.
                readonly property var nodeIds:
                    (nodeType === OrganizationsModel.System
                        || tree.model !== control.organizationsModel
                            ? [model.systemId]
                            : control.organizationsModel.childSystemIds(tree.index(row, 0)))
                        .filter(id => control.enabledSystemIds.includes(id))

                nodeType: model.type
                available: nodeIds.length > 0
                checkState: d.checkState(nodeIds, content.selectedIds)
                highlightRegExp: content.searchRegExp

                onClicked:
                {
                    content.selectedIds =
                        d.toggle(nodeIds, content.selectedIds, checkState === Qt.Checked)
                }
            }
        }

        OrganizationsFilterModel
        {
            id: filterModel

            sourceModel: LinearizationListModel
            {
                sourceModel: content.searching ? control.organizationsModel : null
                autoExpandAll: true

                // The root is reset with the source model and cannot be set without one.
                onSourceModelChanged:
                {
                    if (sourceModel)
                        sourceRoot = control.rootIndex
                }
            }

            showOnly: [OrganizationsModel.System]
            filterRegularExpression: content.searchRegExp
        }
    }

    NxObject
    {
        id: d

        function checkState(ids, selectedIds)
        {
            const selectedCount = ids.filter(id => selectedIds.includes(id)).length

            if (selectedCount === 0)
                return Qt.Unchecked

            return selectedCount === ids.length ? Qt.Checked : Qt.PartiallyChecked
        }

        function toggle(ids, selectedIds, deselect)
        {
            const rest = selectedIds.filter(id => !ids.includes(id))
            return deselect ? rest : rest.concat(ids)
        }

        function siteCountText(count)
        {
            return qsTr("%n sites", "Number of selected sites", count)
        }

        function siteName(cloudSystemId)
        {
            const model = control.organizationsModel
            if (!model)
                return ""

            const nodeIndex = model.indexFromNodeId(NxGlobals.uuid(cloudSystemId))
            const index = nodeIndex.valid ? nodeIndex : model.indexFromSystemId(cloudSystemId)

            return NxGlobals.modelData(index, "display") ?? ""
        }
    }
}
