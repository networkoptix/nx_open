// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Core.Controls

Rectangle
{
    id: control

    property int checkState: Qt.Unchecked

    implicitWidth: 24
    implicitHeight: 24

    radius: 4
    color: control.checkState === Qt.Unchecked
        ? ColorTheme.colors.dark11
        : ColorTheme.colors.green_attention

    border.width: 1
    border.color: ColorTheme.colors.dark13

    ColoredImage
    {
        id: icon

        anchors.centerIn: parent

        visible: control.checkState !== Qt.Unchecked
        sourceSize: Qt.size(20, 20)
        sourcePath: control.checkState === Qt.Checked
            ? "image://skin/20x20/Outline/check.svg"
            : "image://skin/20x20/Outline/minus.svg"
        primaryColor: ColorTheme.colors.dark1
    }
}
