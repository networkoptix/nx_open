// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Mobile.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Mobile.Controls.ToolBarButton"

    component: ToolBarButton
    {
        icon.source: "image://skin/24x24/Outline/close.svg?primary=light10"
    }

    /** The button has no padding, unlike a plain icon button. */
    function test_touchAreaTakesWholeButton()
    {
        const touchArea = control.background
        compare(touchArea.width, control.width)
        compare(touchArea.height, control.height)
    }
}
