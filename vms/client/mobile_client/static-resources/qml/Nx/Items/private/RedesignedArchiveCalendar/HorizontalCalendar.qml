// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Layouts

import Nx.Core
import Nx.Controls

// Landscape layout: the days on the left, the hours and the quick intervals on the right, the
// close and confirm buttons in the rightmost column.
Item
{
    id: layout

    // The calendar state, see RedesignedArchiveCalendar.qml.
    property bool monthPickerVisible: false
    property bool timePickerVisible: false
    property bool canConfirm: false

    property alias locale: weekDaysRow.locale
    property real maximumWidth: mainWindow.width
    property real maximumHeight: mainWindow.height

    // The items shared by the layouts, see RedesignedArchiveCalendar.qml.
    property CalendarHeader headerItem: null
    property ListView monthsListItem: null
    property MonthPicker monthPickerItem: null
    property HoursGrid hoursGridItem: null
    property TimeWheel timeWheelItem: null
    property QuickIntervals quickIntervalsItem: null

    readonly property real kHorizontalPadding: 20
    readonly property real kVerticalPadding: 18
    readonly property real kSpacing: 16
    readonly property real kButtonsColumnWidth: 40

    signal closeClicked()
    signal confirmClicked()

    function resetScroll()
    {
        timePanelFlickable.contentY = 0
    }

    implicitWidth: Math.min(800, maximumWidth)
    implicitHeight: Math.min(360, maximumHeight)

    // The days and the time panels share the width equally, the buttons column is fixed.
    RowLayout
    {
        anchors.fill: parent
        spacing: 0

        Item
        {
            id: daysPanel

            Layout.fillWidth: true
            Layout.fillHeight: true

            LayoutItemProxy
            {
                id: header

                x: layout.kHorizontalPadding
                y: layout.kVerticalPadding
                width: parent.width - 2 * x
                target: layout.headerItem
            }

            Column
            {
                id: days

                anchors.top: header.bottom
                anchors.topMargin: layout.kSpacing
                anchors.bottom: parent.bottom
                anchors.bottomMargin: layout.kVerticalPadding
                x: layout.kHorizontalPadding
                width: parent.width - 2 * x
                spacing: layout.kSpacing
                visible: !layout.monthPickerVisible

                Column
                {
                    id: weekDays

                    width: parent.width
                    spacing: 2

                    CalendarSeparator {}

                    WeekDaysRow
                    {
                        id: weekDaysRow
                        width: parent.width
                    }

                    CalendarSeparator {}
                }

                LayoutItemProxy
                {
                    width: parent.width
                    // Not negative until the RowLayout sets the panel height.
                    height: Math.max(0, days.height - weekDays.height - days.spacing)
                    target: layout.monthsListItem
                }
            }

            LayoutItemProxy
            {
                anchors.fill: days
                visible: layout.monthPickerVisible
                target: layout.monthPickerItem
            }
        }

        Rectangle
        {
            id: timePanel

            Layout.fillWidth: true
            Layout.fillHeight: true
            color: ColorTheme.colors.dark10

            // Small landscape windows (down to 568x300) do not fit the hours and the quick
            // intervals, so the panel scrolls.
            Flickable
            {
                id: timePanelFlickable

                anchors.fill: parent
                visible: !layout.timePickerVisible

                clip: true
                contentWidth: width
                contentHeight: quickIntervals.y + quickIntervals.height + layout.kVerticalPadding
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height

                LayoutItemProxy
                {
                    id: hoursGrid

                    x: layout.kHorizontalPadding
                    y: layout.kVerticalPadding
                    width: parent.width - 2 * x
                    height: 178
                    target: layout.hoursGridItem
                }

                CalendarSeparator
                {
                    id: separator

                    anchors.top: hoursGrid.bottom
                    anchors.topMargin: 20
                    height: 4
                }

                LayoutItemProxy
                {
                    id: quickIntervals

                    anchors.top: separator.bottom
                    anchors.topMargin: 20
                    x: layout.kHorizontalPadding
                    width: parent.width - 2 * x
                    target: layout.quickIntervalsItem
                }
            }

            LayoutItemProxy
            {
                anchors.centerIn: parent
                visible: layout.timePickerVisible
                target: layout.timeWheelItem
            }

            // The wheel fades blend into the panel background.
            Binding
            {
                target: layout.timeWheelItem
                property: "backgroundColor"
                value: timePanel.color
            }
        }

        Rectangle
        {
            id: buttonsColumn

            Layout.preferredWidth: layout.kButtonsColumnWidth
            Layout.fillHeight: true
            color: ColorTheme.colors.dark6

            component ColumnButton: IconButton
            {
                width: parent.width
                height: parent.height / 2
                icon.width: 32
                icon.height: 32
                normalIconColor: ColorTheme.colors.light10
            }

            ColumnButton
            {
                icon.source: "image://skin/32x32/Outline/close.svg?primary=light10"
                onClicked: layout.closeClicked()
            }

            ColumnButton
            {
                y: parent.height / 2
                icon.source: "image://skin/32x32/Outline/check.svg?primary=light10"
                enabled: layout.canConfirm
                onClicked: layout.confirmClicked()

                Rectangle
                {
                    width: parent.width
                    height: 1
                    color: ColorTheme.colors.dark10
                }
            }
        }
    }
}
