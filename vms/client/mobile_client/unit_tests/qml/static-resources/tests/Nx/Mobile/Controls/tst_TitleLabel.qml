// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Mobile.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Mobile.Controls.TitleLabel"

    component: TitleLabel { text: "Title" }

    function test_implicitWidthFollowsLeftPadding()
    {
        const implicitWidth = control.implicitWidth

        // Qt does not update the implicit width by itself only when the text is elided.
        control.width = implicitWidth / 2

        control.leftPadding = 20
        compare(control.implicitWidth, implicitWidth + 20)
    }

    function test_elideModeIsKeptOnLeftPaddingChange()
    {
        control.elide = Text.ElideMiddle
        control.leftPadding = 20
        compare(control.elide, Text.ElideMiddle)
    }
}
