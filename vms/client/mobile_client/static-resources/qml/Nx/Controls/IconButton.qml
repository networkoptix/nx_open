// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl

import Nx.Core
import Nx.Mobile.Controls

Control
{
    id: control

    property bool enabledMask: true
    property bool alwaysCompleteHighlightAnimation: true
    property color normalIconColor: "transparent"
    property color checkedIconColor: normalIconColor
    property color checkedBackgroundColor: ColorTheme.colors.light1
    property int checkedPadding: 0
    property color backgroundColor: "transparent"
    property color disabledBackgroundColor: "transparent"
    property alias icon: iconLabel.icon
    property alias imageSource: iconImage.source
    property bool checkable: false
    property bool checked: false
    property alias indicator: indicator

    // In compact mode the button shrinks to the icon size while the background
    // touch area remains equal to minimal touch size.
    property bool compact: false

    readonly property alias down: d.down

    /**
     * Whether the button has an icon to show, loaded or not. The icon has no change signal, so a
     * binding on `icon.source` is evaluated only once, while the label has an image item exactly
     * when its icon has a source.
     */
    readonly property bool hasIcon: iconLabel.children.length > 0

    signal pressed()
    signal released()
    signal pressAndHold()
    signal canceled()
    signal clicked()

    function toggle()
    {
        if (checkable)
            checked = !checked
    }

    onClicked: toggle()

    onCheckableChanged:
    {
        if (!checkable)
            checked = false
    }

    padding: compact ? 0 : 6

    implicitWidth: compact
        ? contentItem.implicitWidth
        : Math.max(d.minTouchSize, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: compact
        ? contentItem.implicitHeight
        : Math.max(d.minTouchSize, contentItem.implicitHeight + topPadding + bottomPadding)

    icon.color: checkable && checked
        ? checkedIconColor
        : normalIconColor

    contentItem: Item
    {
        implicitWidth: iconLabel.implicitWidth
        implicitHeight: iconLabel.implicitHeight

        IconLabel
        {
            id: iconLabel

            visible: !iconImage.source.toString()
            anchors.centerIn: parent
            opacity: control.enabled && control.enabledMask ? 1.0 : 0.3
        }

        // IconLabel does not support data images with hidpi, so use Image instead.
        Image
        {
            id: iconImage

            visible: !!source.toString()
            anchors.centerIn: parent
            opacity: control.enabled && control.enabledMask ? 1.0 : 0.3
            width: iconLabel.implicitWidth
            height: iconLabel.implicitHeight
            sourceSize: `${source}`.startsWith("data:") ? undefined : Qt.size(width, height)
        }

        Indicator
        {
            id: indicator

            anchors.right: iconLabel.right
            anchors.top: iconLabel.top
            anchors.topMargin: 3
            anchors.rightMargin: 2
            visible: false
        }
    }

    background: MouseArea
    {
        id: background

        anchors.centerIn: parent
        width: control.compact
            ? d.minTouchSize
            : control.width - control.padding * 2
        height: control.compact
            ? d.minTouchSize
            : control.height - control.padding * 2

        function mouseOutsideButton(mouse)
        {
            // A compact button is smaller than its touch area.
            return control.compact
                ? !contains(Qt.point(mouse.x, mouse.y))
                : !control.contains(mapToItem(control, mouse.x, mouse.y))
        }

        onPressed: (mouse) =>
        {
            d.down = true
            control.pressed()
        }

        onPositionChanged: (mouse) => d.down = !mouseOutsideButton(mouse)

        onReleased: (mouse) =>
        {
            d.down = false
            if (mouseOutsideButton(mouse))
            {
                control.canceled()
            }
            else
            {
                control.released()
                control.clicked()
            }
        }

        onPressAndHold: (mouse) => control.pressAndHold()

        onCanceled: () =>
        {
            d.down = false
            control.canceled()
        }

        Rectangle
        {
            id: backgroundRectangle

            anchors.fill: parent
            radius: Math.min(width, height) / 2
            visible: !control.down
            color: control.enabled && control.enabledMask
                ? control.backgroundColor
                : control.disabledBackgroundColor
        }

        Rectangle
        {
            id: checkedRectangle

            anchors.centerIn: parent
            width: parent.width - control.checkedPadding * 2
            height: parent.height - control.checkedPadding * 2
            radius: Math.min(width, height) / 2
            visible: control.checkable && control.checked
            color: control.checkedBackgroundColor
        }

        MaterialEffect
        {
            anchors.fill: parent
            rounded: true
            mouseArea: background
            rippleColor: "transparent"
            alwaysCompleteHighlightAnimation: control.alwaysCompleteHighlightAnimation
        }
    }

    QtObject
    {
        id: d

        property bool down: false

        readonly property int minTouchSize: 40
    }
}
