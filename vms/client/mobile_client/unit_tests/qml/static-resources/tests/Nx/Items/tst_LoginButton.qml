// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    name: "Nx.Items.LoginButton"

    component: LoginButton { width: 200; height: 44 }
    spiedSignals: ["clicked"]

    function test_clicked()
    {
        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_buttonIsHiddenWhileProgressIsShown()
    {
        const connectButton = findById("connectButton")
        compare(connectButton.opacity, 1)

        control.showProgress = true
        tryCompare(connectButton, "opacity", 0)

        control.showProgress = false
        tryCompare(connectButton, "opacity", 1)
    }
}
