// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Ui

PopupBase
{
    id: popup

    icon: "image://skin/48x48/Solid/warning.svg?primary=yellow"
    title: qsTr("Disconnect")
    messages:
    [
        qsTr("Disconnect %1 from %2?", "%1 is a user, %2 is a system").arg(d.user).arg(d.system)
    ]
    messagesTextAlignment: Text.AlignHCenter

    buttonBoxButtons:
    [
        PopupButton
        {
            id: cancelButton

            text: qsTr("Cancel")

            onClicked: popup.close()
        },
        PopupButton
        {
            id: disconnectButton

            text: qsTr("Disconnect")
            accented: true

            onClicked:
            {
                popup.close()
                Workflow.disconnect()
            }
        }
    ]

    QtObject
    {
        id: d

        readonly property bool organizationMode: windowContext.organizationSessionManager.active

        readonly property string user:
            (organizationMode || windowContext.sessionManager.isCloudSession)
                ? cloudUserProfileWatcher.fullName
                : windowContext.mainSystemContext?.userWatcher.userFullName ?? ""
        readonly property string system: organizationMode
            ? windowContext.organizationSessionManager.organizationName
            : windowContext.sessionManager.systemName
    }
}
