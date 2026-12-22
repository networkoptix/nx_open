// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls as QuickControls
import QtQuick.Layouts

import Nx.Mobile.Controls
import Nx.Core

QuickControls.ToolBar
{
    id: toolBar

    property bool useGradientBackground: false

    property alias leftButtonIcon: leftButton.icon
    property alias leftButtonEnabled: leftButton.enabled
    property alias title: label.text
    property alias titleControl: label
    property alias controls: controlsRow.data
    property alias titleOpacity: label.opacity
    property alias titleUnderlineVisible: labelUnderline.visible

    property alias leftControl: leftControlContainer.data
    readonly property alias leftControlArea: leftControlContainer
    property alias centerControl: customCenterControlContainer.data
    property alias rightControl: rightControlContainer.data

    baselineOffset: label.y + label.baselineOffset

    signal leftButtonClicked()

    /**
     * A click on the center area, anywhere except the controls which take clicks. The edges of
     * the tool bar belong to the left and right controls.
     */
    signal clicked()

    implicitHeight: 56

    width: parent
        ? parent.width
        : 200

    background: Loader
    {
        sourceComponent: useGradientBackground
            ? gradientBackground
            : standardBackground
        width: parent.width
        height: parent.height
    }

    contentItem: Item
    {
        clip: true

        Item
        {
            id: leftControlContainer
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 20
            width: 32
            height: 32

            ToolBarButton
            {
                id: leftButton

                anchors.centerIn: parent
                visible: hasIcon
                onClicked: toolBar.leftButtonClicked()
            }
        }

        Item
        {
            id: centerControlContainer
            anchors.verticalCenter: parent.verticalCenter
            anchors.horizontalCenter: parent.horizontalCenter

            anchors.left: leftControlContainer.right
            anchors.leftMargin: 20

            height: parent.height

            MouseArea
            {
                anchors.fill: parent

                onClicked: toolBar.clicked()
            }

            Item
            {
                id: customCenterControlContainer

                anchors.fill: parent
                visible: toolBar.centerControl.length
                data: toolBar.centerControl
            }

            TitleLabel
            {
                id: label

                readonly property real controlsRowWidth:
                    controlsRow.width > 0 ? controlsRow.width + 8 : 0

                readonly property bool fitsInCenter:
                    implicitWidth / 2 < parent.width / 2 - controlsRowWidth

                readonly property bool hasRightControl: rightControlContainer.children.length > 0

                x: fitsInCenter
                    ? Math.max((parent.width - implicitWidth) / 2, 0)
                    : Math.max((parent.width - width - controlsRowWidth) / 2, 0)

                width: fitsInCenter
                    ? implicitWidth
                    : (hasRightControl
                        ? (parent.width - controlsRowWidth)
                        : Math.min(parent.width + 20 + 32, implicitWidth))

                anchors.verticalCenter: parent.verticalCenter
            }

            Canvas
            {
                id: labelUnderline

                anchors.left: label.left
                anchors.right: label.right
                anchors.top: label.bottom
                anchors.topMargin: 4
                height: 1

                visible: label.visible && label.text != ""
                onVisibleChanged:
                {
                    if (visible)
                        requestPaint()
                }

                onPaint:
                {
                    const ctx = getContext("2d")

                    ctx.strokeStyle = ColorTheme.colors.dark16
                    ctx.lineWidth = 1
                    ctx.setLineDash([2, 2]);

                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(width, 0);
                    ctx.stroke();
                }
            }
        }

        Row
        {
            // TODO: This item should probably go away
            id: controlsRow
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: centerControlContainer.right
            spacing: 8
        }

        Row
        {
            id: rightControlContainer
            baselineOffset: toolBar.baselineOffset - y
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: 20
        }
    }

    Component
    {
        id: standardBackground

        Rectangle
        {
            color: ColorTheme.colors.dark4

            Rectangle
            {
                width: parent.width
                height: 1
                anchors.top: parent.bottom
                color: ColorTheme.colors.dark4
            }
        }
    }

    Component
    {
        id: gradientBackground

        Image
        {
            source: "qrc:///images/toolbar_gradient.png"
        }
    }
}
