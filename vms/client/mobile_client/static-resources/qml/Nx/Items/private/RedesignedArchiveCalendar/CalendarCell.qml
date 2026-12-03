// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core

// A single selectable cell of the calendar: a day, an hour or a month. A disabled cell (out of
// the displayed period or unavailable) is dimmed and does not react to clicks.
Item
{
    id: cell

    // The position of the cell in the selection. The selection goes from left to right.
    enum SelectionPosition
    {
        None, //< The cell is not selected.
        Single, //< The selection consists of this cell only.
        Start,
        Middle,
        End
    }

    property alias text: label.text
    property alias font: label.font

    property int selectionPosition: CalendarCell.None
    // The cell represents the current day (hour, month).
    property bool today: false

    property bool hasArchive: false
    property bool anyCameraHasArchive: false
    property color anyCameraArchiveColor: ColorTheme.colors.yellow_bg

    property real radius: 4
    property alias indicatorWidth: indicator.width
    property alias indicatorHeight: indicator.height
    property alias indicatorSpacing: column.spacing

    signal clicked()

    // The design size of a cell, it grows if the content does not fit.
    implicitWidth: Math.max(44, column.implicitWidth)
    implicitHeight: Math.max(44, column.implicitHeight)

    Rectangle
    {
        // The selection edges are emphasized, the cells inside it join into a single strip.
        readonly property bool selectionEdge: cell.selectionPosition !== CalendarCell.None
            && cell.selectionPosition !== CalendarCell.Middle
        readonly property real leftRadius: cell.selectionPosition === CalendarCell.Middle
            || cell.selectionPosition === CalendarCell.End ? 0 : cell.radius
        readonly property real rightRadius: cell.selectionPosition === CalendarCell.Middle
            || cell.selectionPosition === CalendarCell.Start ? 0 : cell.radius

        anchors.fill: parent
        topLeftRadius: leftRadius
        bottomLeftRadius: leftRadius
        topRightRadius: rightRadius
        bottomRightRadius: rightRadius

        color:
        {
            if (selectionEdge)
                return ColorTheme.colors.dark15

            if (mouseArea.pressed)
                return ColorTheme.colors.dark13

            return cell.selectionPosition === CalendarCell.Middle
                ? ColorTheme.colors.dark11
                : "transparent"
        }
    }

    Column
    {
        id: column

        anchors.centerIn: parent

        Text
        {
            id: label

            anchors.horizontalCenter: parent.horizontalCenter

            font.pixelSize: 14
            color:
            {
                if (!cell.enabled)
                    return ColorTheme.colors.dark18

                if (cell.today)
                    return ColorTheme.colors.brand_core

                return cell.selectionPosition !== CalendarCell.None
                    ? ColorTheme.colors.light4
                    : ColorTheme.colors.light10
            }
        }

        Rectangle
        {
            id: indicator

            anchors.horizontalCenter: parent.horizontalCenter

            width: 8
            height: 2
            radius: height / 2
            color: cell.hasArchive ? ColorTheme.colors.green_core : cell.anyCameraArchiveColor
            // The space is kept so the labels of the cells with and without archive are aligned.
            opacity: cell.hasArchive || cell.anyCameraHasArchive ? 1 : 0
        }
    }

    MouseArea
    {
        id: mouseArea

        anchors.fill: parent
        onClicked: cell.clicked()
    }
}
