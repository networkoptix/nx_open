// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.FieldWarning"

    component: FieldWarning { text: "Warning" }

    function test_heightFollowsOpened()
    {
        compare(control.opened, false)
        compare(control.height, 0)

        control.opened = true
        tryCompare(control, "height", control.implicitHeight)

        control.opened = false
        tryCompare(control, "height", 0)
    }
}
