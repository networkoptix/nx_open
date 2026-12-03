// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls

import Nx.Core

DayOfWeekRow
{
    id: control

    implicitHeight: 24
    implicitWidth: 44 * 7
    spacing: 0

    delegate: Text
    {
        text: model.shortName
        font.pixelSize: 10
        font.weight: Font.Medium
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.4
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
        // Unlike the docs say, model.day is 0 for Sunday, as in Locale.weekDays.
        color: control.locale.weekDays.indexOf(model.day) === -1
            ? ColorTheme.colors.red_core
            : ColorTheme.colors.light15
    }
}
