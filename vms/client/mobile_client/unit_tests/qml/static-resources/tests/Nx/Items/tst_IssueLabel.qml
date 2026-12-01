// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    name: "Nx.Items.IssueLabel"

    component: IssueLabel { text: "OFFLINE" }

    function test_implicitSizeFollowsText()
    {
        const label = findById("label")
        verify(control.implicitWidth > label.implicitWidth)
        verify(control.implicitHeight > label.implicitHeight)

        const shortTextWidth = control.implicitWidth
        control.text = "INCOMPATIBLE"
        verify(control.implicitWidth > shortTextWidth)
    }
}
