// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls as Controls

import Nx.Controls
import Nx.Core
import Nx.Core.Controls
import Nx.Mobile
import Nx.Mobile.Controls
import Nx.Mobile.Tutorials
import Nx.Mobile.Ui
import Nx.Screens
import Nx.Ui

import nx.vms.client.core

Controls.ApplicationWindow
{
    id: mainWindow

    objectName: "mainWindow"

    readonly property bool hasNavigationBar: !!windowContext.ui.windowHelpers.navigationBarSize()

    property alias uiContainer: uiContainer
    property alias banner: windowBanner
    property alias tutorials: tutorialsLoader.item

    visible: true

    function backHandler()
    {
        if (d.closeOnBack)
        {
            mainWindow.close()
            return
        }

        d.closeOnBack = true

        snackBar.text = qsTr("Press back again to exit")
        snackBar.open()
    }

    // The desktop build exists to try the layouts out, and its title bar is the only place that
    // is always visible regardless of the screen. Mobile platforms never show the window title.
    title: CoreUtils.isMobilePlatform()
        ? ""
        : appContext.appInfo.productName()
            + " - " + LayoutController.modeName
            + (appContext.settings.forcedLayoutMode >= 0 ? " (forced)" : "")
            + " - " + mainWindow.width + "x" + mainWindow.height

    background: Rectangle
    {
        color: ColorTheme.colors.dark4

        Rectangle
        {
            y: mainWindow.topPadding - height
            width: parent.width
            height: 1
            color: ColorTheme.colors.dark7
            visible: mainWindow.topPadding > 0
        }

        Rectangle
        {
            y: parent.height - mainWindow.bottomPadding
            width: parent.width
            height: 1
            color: ColorTheme.colors.dark7
            visible: mainWindow.bottomPadding > 0
        }
    }

    // Workaround for Qt bug. On iOS main window padding (which should be equal to
    // SafeArea.margins) are not updated, but SafeArea works as expected.
    // So explicitly set all paddings for the main window to the SafeArea values, in whole pixels.
    Binding { target: mainWindow; property: "topPadding"; value: Math.floor(mainWindow.SafeArea.margins.top) }
    Binding { target: mainWindow; property: "bottomPadding"; value: Math.floor(mainWindow.SafeArea.margins.bottom) }
    Binding { target: mainWindow; property: "leftPadding"; value: Math.floor(mainWindow.SafeArea.margins.left) }
    Binding { target: mainWindow; property: "rightPadding"; value: Math.floor(mainWindow.SafeArea.margins.right) }

    Rectangle
    {
        color: ColorTheme.colors.dark7
        anchors.fill: parent

        UiContainer
        {
            id: uiContainer

            anchors.fill: parent
        }
    }

    SnackBar
    {
        id: snackBar

        parent: Controls.Overlay.overlay
        y: mainWindow.height
            - mainWindow.bottomPadding
            - 16
            - (!uiContainer.navigationBar.visible || LayoutController.hasSidePanels
                ? 0
                : StyleHints.navigationBarSize)
            - height

        onClosed: d.closeOnBack = false
    }

    WindowBanner
    {
        id: windowBanner
    }

    SaasPromoBanner
    {
        shown: available && !windowBanner.currentItem
    }

    onActiveFocusItemChanged:
    {
        autoScrollDelayTimer.restart()
        uiContainer.stackView.restoreActiveFocus()
    }

    Timer
    {
        id: autoScrollDelayTimer
        interval: 50
        onTriggered:
        {
            if (activeFocusItem && !NxGlobals.ensureFlickableChildVisible(activeFocusItem))
                NxGlobals.ensureFlickableChildVisible(activeFocusItem.placeholder)
        }
    }

    Connections
    {
        target: uiContainer.stackView

        function onWidthChanged() { autoScrollDelayTimer.restart() }
        function onHeightChanged() { autoScrollDelayTimer.restart() }
    }

    CloudUserProfileWatcher
    {
        id: cloudUserProfileWatcher
        statusWatcher: appContext.cloudStatusWatcher
        readonly property bool isOrgUser:
            appContext.cloudStatusWatcher.status != CloudStatusWatcher.LoggedOut
            && accountBelongsToOrganization
    }

    NxObject
    {
        id: d

        readonly property bool cloudOffline:
            appContext.cloudStatusWatcher.status === CloudStatusWatcher.Offline

        property bool cloudOfflineDelayed: false
        property bool showCloudOfflineWarning: uiContainer.stackView.currentItem
            && uiContainer.stackView.currentItem.objectName === "sessionsScreen"
            && cloudOfflineDelayed

        property bool closeOnBack: false

        BannerSource
        {
            id: siteConnectionBanner

            text: qsTr("Connection lost. Reconnecting...")
            active: windowContext.sessionManager.hasReconnectingSession
            type: Banner.Error
            modal: true
            action: Controls.Action
            {
                text: qsTr("Back to Welcome Screen")
                onTriggered: windowContext.sessionManager.stopSessionByUser()
            }
        }

        BannerSource
        {
            id: cloudConnectionBanner

            text: qsTr("Cannot connect to %1", "%1 is the short cloud name (like 'Cloud')")
                .arg(appContext.appInfo.cloudName())

            active: d.showCloudOfflineWarning && !siteConnectionBanner.active
            type: Banner.Error
            action: Controls.Action
            {
                text: qsTr("Log out")
                onTriggered: appContext.cloudStatusWatcher.logoutWithSsoSessionTermination()
            }
        }

        onCloudOfflineChanged:
        {
            if (cloudOffline)
            {
                cloudWarningDelayTimer.restart()
                return
            }

            cloudWarningDelayTimer.stop()
            cloudOfflineDelayed = false
        }

        Timer
        {
            id: cloudWarningDelayTimer
            interval: 5000
            onTriggered: d.cloudOfflineDelayed = true
        }
    }

    NxObject
    {
        id: appGlobalState

        property var lastOpenedNodeId: NxGlobals.uuid("")
        property string lastOpenedSystemId: "" //< Used to restore site list scroll position.

        // Persists across SessionsScreen recreations (screen is destroyed on session connect).
        property int lastSelectedOrgTab: -1
    }

    // Another user may log in, with other tabs. Reset here, since the Welcome Screen does not
    // exist while a site session or the organization mode is active.
    Connections
    {
        target: appContext.cloudStatusWatcher

        function onStatusChanged()
        {
            if (appContext.cloudStatusWatcher.status === CloudStatusWatcher.LoggedOut)
                appGlobalState.lastSelectedOrgTab = -1
        }
    }

    SsoLogoutController {}

    Loader
    {
        id: tutorialsLoader

        active: appContext.settings.iniConfigValue("enableTutorials")
        sourceComponent: Tutorials {}
    }

    onClosing:
        (close) =>
        {
            // To make sure that we have the correct order of deinitialization we
            // handle window closing manually.
            close.accepted = false

            mainWindow.hide()

            Qt.callLater(() => appContext.closeWindow())
        }

    Component.onCompleted:
    {
        LayoutController.mainWindow = mainWindow

        let startupHandler =
            function()
            {
                if (windowContext.ui.tryRestoreLastUsedConnection())
                    return

                if (windowContext.deprecatedUiController.currentScreen === Controller.UnknownScreen)
                    windowContext.deprecatedUiController.openSessionsScreen()
            };

        CoreUtils.executeLater(startupHandler, this)
    }
}
