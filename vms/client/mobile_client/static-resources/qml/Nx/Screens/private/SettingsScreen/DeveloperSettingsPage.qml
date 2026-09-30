// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls as QuickControls

import Nx.Controls
import Nx.Core
import Nx.Dialogs
import Nx.Screens
import Nx.Settings
import Nx.Ui

import nx.vms.client.core
import nx.vms.client.mobile

BaseSettingsPage
{
    id: settingsScreen

    title: qsTr("Developer Settings")
    padding: 16

    DeveloperSettingsHelper
    {
        id: helper
    }

    Column
    {
        spacing: 16

        width: parent.width

        Button
        {
            text: "Change Log Level: " + helper.logLevel
            onClicked:
            {
                logLevelDialog.open()
            }
        }

        Row
        {
            visible: !d.logSessionId
            spacing: 8
            Button
            {
                text: "Upload logs next"
                onClicked:
                {
                    d.logSessionId = windowContext.logManager.startRemoteLogSession(
                        parseInt(minutesComboBox.currentValue))
                }
            }

            QuickControls.ComboBox
            {
                id: minutesComboBox

                anchors.verticalCenter: parent.verticalCenter
                model: [1, 3, 5, 10, 15, 30]
                width: 80
            }

            Text
            {
                anchors.verticalCenter: parent.verticalCenter
                text: "minute(s)"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
            }
        }

        Row
        {
            spacing: 8

            Text
            {
                text: "Language"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
                anchors.verticalCenter: parent.verticalCenter
            }

            QuickControls.ComboBox
            {
                id: languageComboBox

                model: TranslationListModel {}
                currentIndex: !!appContext.settings.locale
                    ? model.localeIndex(appContext.settings.locale)
                    : -1
                textRole: "display"
                valueRole: "localeCode"
                width: 200

                onCurrentValueChanged: appContext.settings.locale = currentValue
            }
        }

        Row
        {
            id: customCloudHostRow

            spacing: 8
            visible: !supportMetaOrganizations.visible
                || !appContext.settings.supportMetaOrganizations

            TextField
            {
                id: customCloudHostTextField

                text: appContext.settings.customCloudHost
                width: settingsScreen.width / 2
            }

            Button
            {
                text: "Set cloud host"

                onClicked:
                {
                    const value = customCloudHostTextField.text.trim()
                    if (value === appContext.settings.customCloudHost)
                        return

                    appContext.settings.customCloudHost = value
                    d.openRestartDialog()
                }
            }
        }

        Row
        {
            spacing: 8

            visible: appContext.settings.useMaxHardwareDecodersCount

            Text
            {
                text: "Max HW decoders:"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
                anchors.verticalCenter: parent.verticalCenter
            }

            QuickControls.ComboBox
            {
                id: maxHwDecodersComboBox

                model: [
                    { text: "Unlimited", value: 0 },
                    { text: "3", value: 3 }
                ]
                textRole: "text"
                valueRole: "value"
                width: 180
                currentIndex: appContext.settings.maxHardwareDecodersCount === 3 ? 1 : 0
                onActivated:
                {
                    if (currentValue === appContext.settings.maxHardwareDecodersCount)
                        return

                    appContext.settings.maxHardwareDecodersCount = currentValue
                    d.openRestartDialog()
                }
            }
        }

        LabeledSwitch
        {
            id: forceTrafficLoggingSwitch

            width: parent.width
            text: "Force traffic logging"
            checkState: appContext.settings.forceTrafficLogging ? Qt.Checked : Qt.Unchecked
            onCheckStateChanged:
            {
                const value = checkState != Qt.Unchecked
                if (value === appContext.settings.forceTrafficLogging)
                    return

                appContext.settings.forceTrafficLogging = value
            }
        }

        LabeledSwitch
        {
            id: ignoreCustomizationSwitch

            width: parent.width
            text: "Ignore customization"
            checkState: appContext.settings.ignoreCustomization ? Qt.Checked : Qt.Unchecked
            onCheckStateChanged:
            {
                const value = checkState != Qt.Unchecked
                if (value === appContext.settings.ignoreCustomization)
                    return

                appContext.settings.ignoreCustomization = value
                d.openRestartDialog()
            }
        }

        LabeledSwitch
        {
            id: supportMetaOrganizations

            width: parent.width
            text: "Show Meta Organizations"
            visible: Branding.customization() == "default"
            checkState: appContext.settings.supportMetaOrganizations ? Qt.Checked : Qt.Unchecked
            onCheckStateChanged:
            {
                const value = checkState != Qt.Unchecked
                if (value === appContext.settings.supportMetaOrganizations)
                    return

                appContext.settings.supportMetaOrganizations = value
                appContext.settings.customCloudHost = value
                    ? "meta.nxvms.com"
                    : ""
                d.openRestartDialog()
            }
        }

        LabeledSwitch
        {
            id: clientMessageBusSwitch

            width: parent.width
            text: "Client message bus (next connection)"
            checkState: appContext.settings.clientMessageBus ? Qt.Checked : Qt.Unchecked
            onCheckStateChanged:
                appContext.settings.clientMessageBus = checkState != Qt.Unchecked
        }

        LabeledSwitch
        {
            id: showObjectBoxesSwitch

            width: parent.width
            text: "Show object boxes"
            checkState: appContext.settings.showObjectBoxes ? Qt.Checked : Qt.Unchecked

            onCheckStateChanged:
                appContext.settings.showObjectBoxes = checkState != Qt.Unchecked
        }

        LabeledSwitch
        {
            id: timelineTextSearchSwitch

            width: parent.width
            text: "Timeline text search"
            checkState: appContext.settings.timelineTextSearch ? Qt.Checked : Qt.Unchecked
            onCheckStateChanged:
                appContext.settings.timelineTextSearch = checkState != Qt.Unchecked
        }

        Row
        {
            spacing: 8

            visible: Qt.platform.os == "android"

            Text
            {
                text: "Rendering API"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
                anchors.verticalCenter: parent.verticalCenter
            }

            QuickControls.ComboBox
            {
                id: videoRenderingApiComboBox

                model: ["opengles-legacy", "opengles", "vulkan"]
                currentIndex: !!appContext.settings.videoRenderingApi
                    ? model.indexOf(appContext.settings.videoRenderingApi)
                    : -1

                width: 200

                onCurrentValueChanged: {
                    if (appContext.settings.videoRenderingApi == currentValue)
                        return

                    appContext.settings.videoRenderingApi = currentValue
                    d.openRestartDialog()
                }
            }
        }

        Column
        {
            Text
            {
                text: "Client ID:"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
            }

            Text
            {
                font.pixelSize: 16
                text: d.crashpadClientId
                color: ColorTheme.colors.light1
            }

            Button
            {
                text: qsTr("Copy Client ID")
                onClicked: d.copyCrashpadClientIdToClipboard()
            }
        }

        LabeledSwitch
        {
            id: enableCrashUploads

            width: parent.width
            text: "Upload client crashdumps"
            checkState: appContext.settings.crashReportingEnabled ? Qt.Checked : Qt.Unchecked
            onCheckStateChanged:
            {
                const value = checkState != Qt.Unchecked
                if (value === appContext.settings.crashReportingEnabled)
                    return

                appContext.settings.crashReportingEnabled = value
                d.openRestartDialog()
            }
        }

        Column
        {
            visible: !!d.logSessionId

            Text
            {
                text: "Copied to clipboard:"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
            }

            Text
            {
                font.pixelSize: 16
                text: d.logSessionId
                color: ColorTheme.colors.light1
            }

            Button
            {
                text: qsTr("Copy log ID")
                onClicked: d.copySessionIdToClipboard()
            }
        }

        Button
        {
            visible: d.crashdumpsEnabled
            text: qsTr("Force Crash")
            color: ColorTheme.colors.red_core
            onClicked: NxGlobals.forceCrash()
        }

        LabeledSwitch
        {
            id: forceDeployByQrCodeFeatureSwitch

            width: parent.width
            text: "Force QR code feature"
            checkState: appContext.settings.forceDeployByQrCodeFeature ? Qt.Checked : Qt.Unchecked
            onCheckStateChanged:
                appContext.settings.forceDeployByQrCodeFeature = (checkState !== Qt.Unchecked)
        }

        Row
        {
            spacing: 8

            Text
            {
                text: "Layout mode"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
                anchors.verticalCenter: parent.verticalCenter
            }

            QuickControls.ComboBox
            {
                id: layoutModeComboBox

                model: [
                    { text: "Auto", value: -1 },
                    { text: "Horizontal compact", value: LayoutMode.HorizontalCompact },
                    { text: "Compact", value: LayoutMode.Compact },
                    { text: "Medium", value: LayoutMode.Medium },
                    { text: "Expanded", value: LayoutMode.Expanded }
                ]
                textRole: "text"
                valueRole: "value"
                currentValue: appContext.settings.forcedLayoutMode
                implicitContentWidthPolicy: QuickControls.ComboBox.WidestText
                onActivated: appContext.settings.forcedLayoutMode = currentValue
            }
        }

        Row
        {
            spacing: 8

            Text
            {
                text: "Side panel width"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
                anchors.verticalCenter: parent.verticalCenter
            }

            QuickControls.SpinBox
            {
                from: 100
                to: 500
                value: appContext.settings.sidePanelWidth
                onValueModified: appContext.settings.sidePanelWidth = value
            }
        }

        Row
        {
            spacing: 8

            Text
            {
                text: "Content area minimum width"
                font.pixelSize: 16
                color: ColorTheme.colors.light16
                anchors.verticalCenter: parent.verticalCenter
            }

            QuickControls.SpinBox
            {
                from: 300
                to: 700
                value: appContext.settings.contentAreaMinWidth
                onValueModified: appContext.settings.contentAreaMinWidth = value
            }
        }

        Button
        {
            text: "Reset completed tutorials"
            onClicked: appContext.settings.completedTutorials = []
        }

        Button
        {
            text: "Reset SaaS promo banner"
            onClicked: appContext.settings.dismissedSaasPromo = []
        }
    }

    ItemSelectionDialog
    {
        id: logLevelDialog
        title: qsTr("Log Level")
        currentItem: helper.logLevel
        onCurrentItemChanged: helper.logLevel = currentItem
        model: [
            "NONE",
            "ALWAYS",
            "ERROR",
            "WARNING",
            "INFO",
            "DEBUG1",
            "DEBUG2"]
    }

    NxObject
    {
        id: d

        function copySessionIdToClipboard()
        {
            if (logSessionId)
                windowContext.ui.windowHelpers.copyToClipboard(d.logSessionId)
        }

        function copyCrashpadClientIdToClipboard()
        {
            windowContext.ui.windowHelpers.copyToClipboard(d.crashpadClientId)
        }

        function openRestartDialog()
        {
            Workflow.openDialog(Qt.resolvedUrl("RestartRequiredPopup.qml"))
        }

        property string logSessionId: windowContext.logManager.remoteLogSessionId()
        property string crashpadClientId: NxGlobals.getCrashpadClientId()
        property bool crashdumpsEnabled: false

        onLogSessionIdChanged: copySessionIdToClipboard()
        Component.onCompleted: {
            copySessionIdToClipboard()
            // Prevent showing crash button just after enabling crashdump uploads - the app should
            // be restarted first to apply changes.
            crashdumpsEnabled = appContext.settings.crashReportingEnabled
        }
    }
}
