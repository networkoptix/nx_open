// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Nx.Core
import Nx.Core.Controls
import Nx.Mobile.Controls
import Nx.Models

TreeViewDelegate
{
    id: control

    property int nodeType: OrganizationsModel.None
    property bool available: true
    property alias checkState: checkBoxIndicator.checkState
    property var highlightRegExp: new RegExp()

    property color foregroundColor: control.checkState === Qt.Checked
        ? ColorTheme.colors.light1
        : ColorTheme.colors.light10

    implicitHeight: 40

    spacing: 10
    topPadding: 0
    bottomPadding: 0

    background: null

    indicator: ColoredImage
    {
        anchors.verticalCenter: parent.verticalCenter

        x: control.leftMargin + control.depth * control.indentation

        sourcePath: control.expanded
            ? "image://skin/20x20/Solid/arrow_open.svg"
            : "image://skin/20x20/Solid/arrow_right.svg"
        sourceSize: Qt.size(20, 20)
        primaryColor: ColorTheme.colors.dark17
        opacity: control.available ? 1.0 : 0.3
    }

    contentItem: RowLayout
    {
        spacing: 4

        ColoredImage
        {
            id: icon

            Layout.alignment: Qt.AlignVCenter

            sourcePath:
            {
                switch (control.nodeType)
                {
                    case OrganizationsModel.Organization:
                        return "image://skin/20x20/Solid/organization.svg"
                    case OrganizationsModel.Folder:
                        return control.expanded
                            ? "image://skin/20x20/Solid/folder_open.svg"
                            : "image://skin/20x20/Solid/folder_close.svg"
                    case OrganizationsModel.System:
                        return "image://skin/20x20/Solid/site_local.svg"
                    default:
                        return ""
                }
            }

            sourceSize: Qt.size(20, 20)
            primaryColor: control.foregroundColor
            opacity: control.available ? 1.0 : 0.3
        }

        Text
        {
            id: label

            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter

            text: NxGlobals.highlightMatch(control.model.display ?? "",
                control.highlightRegExp, ColorTheme.colors.yellow_l)
            textFormat: Text.StyledText
            elide: Text.ElideRight
            color: control.foregroundColor
            font.pixelSize: 14
            font.weight: Font.Normal
            opacity: control.available ? 1.0 : 0.3
        }

        CheckBoxIndicator
        {
            id: checkBoxIndicator

            Layout.alignment: Qt.AlignVCenter

            visible: control.available
        }

        ColoredImage
        {
            id: notificationIndicator

            Layout.alignment: Qt.AlignVCenter

            visible: !control.available
            sourcePath: "image://skin/24x24/Outline/notification_off.svg"
            sourceSize: Qt.size(24, 24)
            primaryColor: ColorTheme.colors.light10
        }
    }
}
