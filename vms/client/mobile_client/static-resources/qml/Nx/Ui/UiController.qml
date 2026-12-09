// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick 2.6
import QtQuick.Controls 2.4

import Nx.Core 1.0
import Nx.Mobile 1.0
import Nx.Mobile.Controls 1.0
import Nx.Ui 1.0

import nx.vms.client.mobile 1.0

NxObject
{
    property StackView stackView

    Connections
    {
        target: windowContext.deprecatedUiController

        function onConnectToServerScreenRequested(host, user, password, operationId)
        {
            Workflow.openConnectToServerScreen(host, user, password, operationId)
        }

        function onResourcesScreenRequested(filterIds)
        {
            Workflow.openResourcesScreen(windowContext.sessionManager.systemName, filterIds)
        }

        function onVideoScreenRequested(cameraResource, timestamp)
        {
            Workflow.openVideoScreen(cameraResource, timestamp)
        }

        function onSessionsScreenRequested()
        {
            // The Welcome Screen may be requested in the Organization mode, e.g. by a link to a
            // Site. It is opened when the session ends.
            if (windowContext.organizationSessionManager.active)
            {
                windowContext.organizationSessionManager.logOut()
                return
            }

            Workflow.openSessionsScreen()
        }

        function onGenericError(title, errorText)
        {
            // Defer, so a dialog emitted alongside a screen stack change (e.g. on forced
            // logout) is created after the change and owned by the screen which survives it.
            Qt.callLater(() => Workflow.openStandardPopup(title, errorText))
        }

        function onTwoFactorAuthError(title, errorText)
        {
            Qt.callLater(() => Workflow.openDialog(
                Qt.resolvedUrl("../Web/TwoFactorAuthenticationErrorDialog.qml"),
                {
                    "title": title,
                    "messages": [errorText]
                }))
        }
    }

    Connections
    {
        target: windowContext.organizationSessionManager

        function onOrganizationChanged()
        {
            if (windowContext.organizationSessionManager.active)
                Workflow.openOrganizationScreen()
        }

        function onSessionEnded(reason)
        {
            // A Cloud log out is explained by its own means, like it is for a site session.
            if (reason === OrganizationSessionManager.AccessLost)
                Workflow.showBanner(qsTr("Failed to access organization"), Banner.Error)

            // Keeps the screen of a site session which has ended this one.
            Workflow.openDefaultScreen()
        }
    }

    Binding
    {
        target: windowContext.deprecatedUiController
        property: "currentScreen"
        value: d.screenByName(stackView && stackView.currentItem
            ? stackView.currentItem.objectName
            : "")
    }

    NxObject
    {
        id: d

        function screenByName(screenName)
        {
            switch (screenName)
            {
                case "sessionsScreen":
                    return Controller.SessionsScreen
                case "customConnectionScreen":
                    return Controller.CustomConnectionScreen
                case "resourcesScreen":
                    return Controller.ResourcesScreen
                case "videoScreen":
                    return Controller.VideoScreen
                case "settingsScreen":
                    return Controller.SettingsScreen
                case "loginToCloudScreen":
                    return Controller.LoginToCloudScreen
                case "digestLoginToCloudScreen":
                    return Controller.DigestLoginToCloudScreen
                case "cameraSettingsScreen":
                    return Controller.CameraSettingsScreen
                case "eventSearchScreen":
                    return Controller.EventSearchScreen
                case "detailsScreen":
                    return Controller.DetailsScreen
                case "eventSearchMenuScreen":
                    return Controller.EventSearchMenuScreen
                case "feedScreen":
                    return Controller.FeedScreen
                case "menuScreen":
                    return Controller.MenuScreen
                case "organizationScreen":
                    return Controller.OrganizationScreen
                default:
                    return Controller.UnknownScreen
            }
        }
    }
}
