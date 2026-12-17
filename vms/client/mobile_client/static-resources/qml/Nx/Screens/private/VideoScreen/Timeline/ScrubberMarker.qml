// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core

// Marks the position of a timeline in the scrubber mode, which stays in place while the timeline
// scrolls under it. A placeholder: a white line as long and as thick as the item.
Item
{
    Rectangle
    {
        anchors.fill: parent
        color: ColorTheme.colors.light1
    }
}
