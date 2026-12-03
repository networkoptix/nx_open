// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core

import nx.vms.client.core

Item
{
    id: control

    property alias year: monthListModel.year
    property alias timeZone: monthListModel.timeZone
    property alias locale: monthListModel.locale
    property alias periodStorage: monthListModel.periodStorage
    property alias allCamerasPeriodStorage: monthListModel.allCamerasPeriodStorage

    // Months are counted from 0, like in JavaScript.
    property int activeMonth: -1
    property int currentMonth: -1
    // The months after this one are in the future and are not available.
    property int lastMonth: 11

    signal monthClicked(int month)

    Grid
    {
        id: grid

        readonly property real cellWidth: (width - columnSpacing * (columns - 1)) / columns
        readonly property real cellHeight: height / rows

        anchors.fill: parent

        columns: 3
        rows: 4
        columnSpacing: 4

        Repeater
        {
            model: MonthListModel
            {
                id: monthListModel
            }

            CalendarCell
            {
                width: grid.cellWidth
                height: grid.cellHeight

                radius: 6
                text: control.locale.standaloneMonthName(model.month, Locale.ShortFormat)
                font.pixelSize: 16
                font.weight: Font.Medium
                font.capitalization: Font.AllUppercase

                indicatorWidth: 16
                indicatorHeight: 4
                indicatorSpacing: 4

                enabled: model.month <= control.lastMonth
                selectionPosition: model.month === control.activeMonth
                    ? CalendarCell.Single
                    : CalendarCell.None
                today: model.month === control.currentMonth
                hasArchive: model.hasArchive
                anyCameraHasArchive: model.anyCameraHasArchive
                anyCameraArchiveColor: ColorTheme.transparent(ColorTheme.colors.green_d1, 0.5)

                onClicked: control.monthClicked(model.month)
            }
        }
    }
}
