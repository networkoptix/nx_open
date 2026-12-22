// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls

import Nx.Core
import Nx.Core.Controls
import Nx.Mobile.Controls
import Nx.Ui

/**
 * Popup next to a side panel of the screen, shown while `item` is set.
 */
Popup
{
    id: control

    required property AdaptiveScreen screen
    property int edge: Qt.LeftEdge //< Side of the screen with the panel.
    property Item item: null
    property string title: ""
    property Action action: null

    parent: d.screenPanel
    x: d.atLeftEdge ? d.screenPanel.width + screen.spacing : -width - screen.spacing
    height: d.screenPanel.height
    width: StyleHints.sheetWidth
    closePolicy: Popup.CloseOnPressOutsideParent | Popup.CloseOnEscape
    visible: !!item
    modal: false
    padding: 0

    contentItem: Panel
    {
        id: popupPanel

        item: control.item
        title: control.title
        color: ColorTheme.colors.dark5

        onCloseButtonClicked: control.close()

        TextButton
        {
            id: actionButton

            parent: popupPanel.availableHeaderArea
            anchors.right: parent?.right
            anchors.verticalCenter: parent?.verticalCenter

            padding: 0
            action: control.action
            visible: !!action
        }
    }

    Connections
    {
        target: d.screenPanel
        enabled: control.visible

        function onVisibleChanged()
        {
            if (!d.screenPanel.visible)
                control.close()
        }
    }

    CustomPopupDimmer
    {
        id: dimmer

        parent: control.screen

        // The layout of the panels fills the screen, so `x` of the panel is in its coordinates.
        anchors.fill: parent
        anchors.leftMargin: d.atLeftEdge ? d.screenPanel.x + control.x + control.width : 0
        anchors.rightMargin: d.atLeftEdge ? 0 : parent.width - d.screenPanel.x - control.x

        popup: control
        color: ColorTheme.transparent(ColorTheme.colors.dark1, 0.5)
    }

    NxObject
    {
        id: d

        readonly property bool atLeftEdge: control.edge !== Qt.RightEdge
        readonly property Panel screenPanel:
            atLeftEdge ? control.screen.leftPanel : control.screen.rightPanel
    }
}
