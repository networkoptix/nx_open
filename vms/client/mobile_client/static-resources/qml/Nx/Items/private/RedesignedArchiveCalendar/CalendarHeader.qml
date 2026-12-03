// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

import Nx.Core
import Nx.Controls

Item
{
    id: control

    property alias text: label.text
    property alias backEnabled: backButton.enabled
    property alias forwardEnabled: forwardButton.enabled

    signal backClicked()
    signal forwardClicked()
    signal labelClicked()

    // The label is centered between the buttons of the same width.
    implicitWidth: backButton.width + label.implicitWidth + forwardButton.width
    implicitHeight: 32

    component ArrowButton: IconButton
    {
        width: 32
        height: 32
        padding: 0 //< The touch area is the button size reduced by the padding.

        focusPolicy: Qt.NoFocus

        icon.width: 20
        icon.height: 20
        normalIconColor: down ? ColorTheme.colors.light4 : ColorTheme.colors.light10
    }

    ArrowButton
    {
        id: backButton

        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        icon.source: "image://skin/20x20/Outline/arrow_left.svg?primary=light10"
        onClicked: control.backClicked()
    }

    Text
    {
        id: label

        anchors.centerIn: parent
        height: parent.height
        leftPadding: 10
        rightPadding: 10
        verticalAlignment: Text.AlignVCenter

        color: labelMouseArea.pressed ? ColorTheme.colors.light4 : ColorTheme.colors.light10
        font.pixelSize: 16
        font.weight: Font.Medium

        MouseArea
        {
            id: labelMouseArea

            anchors.fill: parent
            onClicked: control.labelClicked()
        }
    }

    ArrowButton
    {
        id: forwardButton

        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        icon.source: "image://skin/20x20/Outline/arrow_right.svg?primary=light10"
        onClicked: control.forwardClicked()
    }
}
