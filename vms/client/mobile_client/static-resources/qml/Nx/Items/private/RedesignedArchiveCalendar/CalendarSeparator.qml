// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core

// A horizontal line between the parts of the calendar. Fills the parent width, thicker lines set
// the height.
Rectangle
{
    width: parent?.width ?? 0
    implicitHeight: 1
    color: ColorTheme.colors.dark12
}
