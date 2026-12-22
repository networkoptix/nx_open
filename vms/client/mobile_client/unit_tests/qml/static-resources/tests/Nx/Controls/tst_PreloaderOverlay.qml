// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.PreloaderOverlay"

    component: PreloaderOverlay {}

    function test_takesFocusWhenOpened()
    {
        control.open()
        tryCompare(control, "opened", true)

        // The popup has the focus anyway, it is the content that must get it.
        tryCompare(control.contentItem, "activeFocus", true)
    }
}
