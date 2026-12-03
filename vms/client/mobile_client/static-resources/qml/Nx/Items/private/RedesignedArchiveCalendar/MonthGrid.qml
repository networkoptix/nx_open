// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core

import nx.vms.client.core
import nx.vms.common

Item
{
    id: control

    property real currentTimeMs: NxGlobals.syncNowMs()

    // The selected period. Negative values mean no selection.
    property real selectionStartMs: -1
    property real selectionEndMs: -1

    property alias timeZone: calendarModel.timeZone
    property alias locale: calendarModel.locale
    property alias year: calendarModel.year
    property alias month: calendarModel.month
    property alias periodStorage: calendarModel.periodStorage
    property alias allCamerasPeriodStorage: calendarModel.allCamerasPeriodStorage

    property real rowSpacing: 8

    readonly property bool hasSelection: selectionStartMs >= 0 && selectionEndMs > selectionStartMs
    readonly property var selectionPeriod: hasSelection
        ? NxGlobals.timePeriodFromInterval(selectionStartMs, selectionEndMs)
        : null

    signal dayClicked(var dayRange)

    Grid
    {
        id: grid

        readonly property real cellWidth: width / columns
        readonly property real cellHeight: (height - rowSpacing * (rows - 1)) / rows

        anchors.fill: parent

        columns: 7
        rows: 6
        rowSpacing: control.rowSpacing

        Repeater
        {
            model: CalendarModel
            {
                id: calendarModel
            }

            CalendarCell
            {
                readonly property QnTimePeriod dayRange: model.timeRange
                // QDate becomes a JS Date at the UTC start of the day, so its parts are read with
                // the UTC getters: the local ones give the previous day in zones west of UTC.
                // The edge days of the neighbour months are shown, but are not a part of it.
                readonly property bool inMonth: model.date.getUTCMonth() === control.month - 1
                readonly property bool isSelectionStart:
                    control.hasSelection && dayRange.contains(control.selectionStartMs)
                readonly property bool isSelectionEnd:
                    control.hasSelection && dayRange.contains(control.selectionEndMs - 1)

                width: grid.cellWidth
                height: grid.cellHeight

                text: model.date.getUTCDate()
                // The current time is updated while the calendar is open, unlike isFutureDate.
                enabled: inMonth && dayRange.startTimeMs <= control.currentTimeMs
                today: inMonth && dayRange.contains(control.currentTimeMs)
                selectionPosition:
                {
                    if (!inMonth || !control.hasSelection)
                        return CalendarCell.None

                    if (isSelectionStart && isSelectionEnd)
                        return CalendarCell.Single

                    if (isSelectionStart)
                        return CalendarCell.Start

                    if (isSelectionEnd)
                        return CalendarCell.End

                    return dayRange.intersects(control.selectionPeriod)
                        ? CalendarCell.Middle
                        : CalendarCell.None
                }
                hasArchive: inMonth && model.hasArchive
                anyCameraHasArchive: inMonth && model.anyCameraHasArchive

                onClicked: control.dayClicked(dayRange)
            }
        }
    }
}
