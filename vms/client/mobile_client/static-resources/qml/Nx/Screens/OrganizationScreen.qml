// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import nx.vms.client.mobile

/**
 * View screen of the Organization mode: the screen of the Site mode with the Organization tree in
 * the Resources panel.
 */
ResourcesScreen
{
    id: organizationScreen

    objectName: "organizationScreen"

    readonly property string organizationName:
        windowContext.organizationSessionManager.organizationName

    resourceTreeModel: OrganizationTreeModel
    {
        structureWatcher: windowContext.organizationSessionManager.structureWatcher
    }

    // Until the session is loaded, it is not known what to show.
    resourceTree.loading: !windowContext.organizationSessionManager.loaded
    resourceTree.searchVisible: false
    resourceTree.defaultExpandDepth: 0

    // The Organization may have no Sites available to the user. As on the Sessions screen.
    resourceTree.emptyTreeImageSource: "image://skin/64x64/Outline/nosite.svg?primary=light10"
    resourceTree.emptyTreeText: qsTr("No Sites")
    resourceTree.emptyTreeDescription:
        qsTr("Connect a site to the organization to access it here")

    splashTitle: organizationName
    leftPanel.title: organizationName

    // The Organization has no layout of all its devices yet, so the grid is empty without a layout.
    camerasGridTitle: organizationName

    // There is no Site session, the tree shows the loading of the Organization one.
    siteSessionLoading: false
}
