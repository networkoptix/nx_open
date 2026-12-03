// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core

// Predefined periods ending now.
Flow
{
    id: control

    enum Interval
    {
        None,
        Last7Days,
        Last14Days,
        Last30Days,
        Last3Months,
        Last12Months,
        MonthToDate,
        QuarterToDate,
        AllTime
    }

    property int activeInterval: QuickIntervals.None

    signal intervalClicked(int interval)

    spacing: 8

    Repeater
    {
        model: [
            {"interval": QuickIntervals.Last7Days, "text": qsTr("Last 7 days")},
            {"interval": QuickIntervals.Last14Days, "text": qsTr("Last 14 days")},
            {"interval": QuickIntervals.Last30Days, "text": qsTr("Last 30 days")},
            {"interval": QuickIntervals.Last3Months, "text": qsTr("Last 3 months")},
            {"interval": QuickIntervals.Last12Months, "text": qsTr("Last 12 months")},
            {"interval": QuickIntervals.MonthToDate, "text": qsTr("Month to date")},
            {"interval": QuickIntervals.QuarterToDate, "text": qsTr("Quarter to date")},
            {"interval": QuickIntervals.AllTime, "text": qsTr("All time")}
        ]

        Rectangle
        {
            id: tag

            readonly property bool active: modelData.interval === control.activeInterval

            width: Math.min(tagText.implicitWidth, control.width)
            height: 28
            radius: 4
            color:
            {
                if (active)
                    return ColorTheme.colors.dark15

                return mouseArea.pressed ? ColorTheme.colors.dark13 : ColorTheme.colors.dark11
            }

            Text
            {
                id: tagText

                anchors.centerIn: parent
                width: parent.width

                leftPadding: 12
                rightPadding: 12
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight

                text: modelData.text
                color: tag.active ? ColorTheme.colors.light4 : ColorTheme.colors.light10
                font.pixelSize: 14
            }

            MouseArea
            {
                id: mouseArea

                anchors.fill: parent
                onClicked: control.intervalClicked(modelData.interval)
            }
        }
    }
}
