// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core

import nx.vms.client.core
import nx.vms.common

Item
{
    id: control

    property var locale: Qt.locale()
    property alias date: dayHoursModel.date
    property alias timeZone: dayHoursModel.timeZone
    property alias periodStorage: dayHoursModel.periodStorage
    property alias allCamerasPeriodStorage: dayHoursModel.allCamerasPeriodStorage

    property real currentTimeMs: NxGlobals.syncNowMs()

    // The selected period. Negative values mean no selection.
    property real selectionStartMs: -1
    property real selectionEndMs: -1

    property real rowSpacing: 4

    readonly property alias amPmTime: dayHoursModel.amPmTime

    signal hourClicked(int hour, var hourRange)

    DayHoursModel
    {
        id: dayHoursModel

        amPmTime: !NxGlobals.is24HoursTimeFormat()
    }

    Grid
    {
        id: grid

        readonly property real cellWidth: width / columns
        readonly property real cellHeight: (height - rowSpacing * (rows - 1)) / rows

        anchors.fill: parent

        rows: 4
        columns: 6
        flow: Grid.TopToBottom
        rowSpacing: control.rowSpacing

        Repeater
        {
            model: dayHoursModel

            CalendarCell
            {
                // The model has no time range until a valid day is set, an empty period is used.
                readonly property QnTimePeriod hourRange: model.timeRange
                    ?? NxGlobals.timePeriodFromInterval(0, 0)
                readonly property bool hourValid: model.isHourValid

                width: grid.cellWidth
                height: grid.cellHeight

                text:
                {
                    if (!dayHoursModel.amPmTime)
                        return `${model.display}:00`

                    const suffix = model.hour < 12 ? control.locale.amText : control.locale.pmText
                    return `${model.display} ${suffix}`
                }

                enabled: hourValid
                    && hourRange.startTimeMs <= control.currentTimeMs
                today: enabled && hourRange.contains(control.currentTimeMs)
                // Only a single hour can be selected.
                selectionPosition: enabled
                    && hourRange.startTimeMs === control.selectionStartMs
                    && hourRange.endTimeMs === control.selectionEndMs
                        ? CalendarCell.Single
                        : CalendarCell.None
                hasArchive: control.enabled && model.hasArchive
                anyCameraHasArchive: control.enabled && model.anyCameraHasArchive

                onClicked: control.hourClicked(model.hour, hourRange)
            }
        }
    }
}
