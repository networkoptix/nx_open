// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick 2.0
import QtQuick.Controls 2.4

import Nx.Controls 1.0
import Nx.Core.Controls 1.0
import Nx.Core.Items 1.0

Popup
{
    id: control

    closePolicy: Popup.NoAutoClose
    focus: true

    anchors.centerIn: parent
    width: parent.width
    height: parent.height

    background: null

    contentItem: Item
    {
        NxDotPreloader
        {
            anchors.centerIn: parent
        }
    }

    onVisibleChanged:
    {
        if (visible)
            contentItem.forceActiveFocus()
    }
}
