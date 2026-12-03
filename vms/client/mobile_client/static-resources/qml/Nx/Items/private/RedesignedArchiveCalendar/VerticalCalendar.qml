// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Layouts

import Nx.Core
import Nx.Mobile.Controls as Mobile

// Portrait layout: a bottom sheet with the days, the hours, the quick intervals and the buttons.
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

    // The vertical swipe is given to the content when it doesn't fit the screen.
    readonly property bool monthSwipeAllowed: !flickable.interactive

    readonly property real kPadding: 20
    readonly property real kSpacing: 16

    signal closeClicked()
    signal confirmClicked()

    function resetScroll()
    {
        flickable.contentY = 0
    }

    implicitWidth: maximumWidth
    implicitHeight: Math.min(
        headerColumn.height + content.implicitHeight + footer.height,
        maximumHeight * 0.9)

    Column
    {
        id: headerColumn

        width: parent.width
        topPadding: 8
        spacing: layout.kSpacing

        Rectangle
        {
            id: handle

            anchors.horizontalCenter: parent.horizontalCenter
            width: 42
            height: 3
            radius: 6
            color: ColorTheme.colors.dark15
        }

        LayoutItemProxy
        {
            x: layout.kPadding
            width: parent.width - 2 * x
            target: layout.headerItem
        }

        Item
        {
            width: 1
            height: 1
        }
    }

    Flickable
    {
        id: flickable

        anchors.top: headerColumn.bottom
        anchors.bottom: footer.top
        width: parent.width

        clip: true
        contentWidth: width
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height && !layout.monthPickerVisible

        Column
        {
            id: content

            x: layout.kPadding
            width: parent.width - 2 * x
            spacing: layout.kSpacing
            visible: !layout.monthPickerVisible

            Column
            {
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
                target: layout.monthsListItem
            }

            CalendarSeparator
            {
                height: 2
            }

            Item
            {
                width: parent.width
                height: 4 * 44 + 3 * 4

                LayoutItemProxy
                {
                    anchors.fill: parent
                    visible: !layout.timePickerVisible
                    target: layout.hoursGridItem
                }

                LayoutItemProxy
                {
                    anchors.centerIn: parent
                    visible: layout.timePickerVisible
                    target: layout.timeWheelItem
                }
            }

            CalendarSeparator
            {
                x: -layout.kPadding
                width: layout.width
                height: 4
            }

            LayoutItemProxy
            {
                width: parent.width
                target: layout.quickIntervalsItem
            }
        }
    }

    LayoutItemProxy
    {
        anchors.fill: flickable
        anchors.leftMargin: layout.kPadding
        anchors.rightMargin: layout.kPadding
        visible: layout.monthPickerVisible
        target: layout.monthPickerItem
    }

    // The wheel fades blend into the sheet background.
    Binding
    {
        target: layout.timeWheelItem
        property: "backgroundColor"
        value: ColorTheme.colors.dark9
    }

    Item
    {
        id: footer

        anchors.bottom: parent.bottom
        width: parent.width
        height: 44 + 2 * layout.kPadding

        Row
        {
            x: layout.kPadding
            y: layout.kPadding
            width: parent.width - 2 * x
            spacing: 12
            visible: !layout.monthPickerVisible

            Mobile.Button
            {
                width: (parent.width - parent.spacing) / 2
                height: 44
                type: Mobile.Button.Type.LightInterface
                text: qsTr("Cancel")
                onClicked: layout.closeClicked()
            }

            Mobile.Button
            {
                width: (parent.width - parent.spacing) / 2
                height: 44
                type: Mobile.Button.Type.Brand
                text: qsTr("Confirm")
                enabled: layout.canConfirm
                onClicked: layout.confirmClicked()
            }
        }
    }
}
