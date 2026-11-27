// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Controls
import Nx.Ui

import nx.vms.client.core

Page
{
    id: menuScreen

    objectName: "menuScreen"

    title: ""
    leftButtonIcon.source: ""

    ListView
    {
        id: buttonsView

        x: 16
        y: 16
        width: parent.width - x * 2
        height: parent.height - y * 2
        spacing: 6
        verticalLayoutDirection: ListView.BottomToTop

        model: ObjectModel
        {
            MenuButtonItem
            {
                id: disconnectButton

                icon.source: "image://skin/24x24/Outline/logout.svg"
                text: d.organizationMode
                    ? windowContext.organizationSessionManager.organizationName
                    : windowContext.sessionManager.systemName
                customAreaComponent: disconnectButtonCustomArea

                onClicked: Workflow.disconnect()
            }

            MenuButtonItem
            {
                id: settingsButton

                icon.source: "image://skin/24x24/Outline/settings.svg"
                text: qsTr("App Settings")
                onClicked: Workflow.openSettingsScreen(/*push*/ false)
            }

            MenuButtonItem
            {
                id: addServerButton

                icon.source: "image://skin/24x24/Outline/qr.svg"
                text: qsTr("Add Server")
                visible: !d.organizationMode
                    && windowContext.mainSystemContext.featureAccess.canUseDeployByQrFeature
                height: visible ? implicitHeight : 0
                onClicked: windowContext.mainSystemContext.deploymentManager.deployNewServer()
            }
        }
    }

    Component
    {
        id: disconnectButtonCustomArea

        Column
        {
            width: parent.width

            spacing: 12

            Text
            {
                id: loggedAsText

                width: parent.width
                elide: Text.ElideRight

                text: qsTr("Logged in as %1", "%1 is a user name").arg(d.userName)
                font.pixelSize: 14
                font.weight: 400
                color: ColorTheme.colors.light14
            }

            Text
            {
                id: disconnectText

                width: parent.width
                height: 24
                elide: Text.ElideRight

                text: qsTr("Disconnect")
                font.pixelSize: 16
                font.weight: 500
                color: ColorTheme.colors.red
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    QtObject
    {
        id: d

        readonly property bool organizationMode: windowContext.organizationSessionManager.active

        readonly property string userName:
        {
            if (organizationMode)
                return cloudUserProfileWatcher.shortName

            return windowContext.sessionManager.isCloudSession
                ? cloudUserProfileWatcher.fullName
                : (windowContext.mainSystemContext?.userWatcher.userFullName ?? "")
        }
    }
}
