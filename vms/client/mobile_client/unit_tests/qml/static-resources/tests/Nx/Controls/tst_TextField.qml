// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Core
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.TextField"

    component: TextField {}

    function test_colors_data()
    {
        return [
            {
                tag: "normal",
                showError: false,
                color: ColorTheme.colors.light1,
                activeColor: ColorTheme.colors.brand_core,
                inactiveColor: ColorTheme.colors.dark7
            },
            {
                tag: "error",
                showError: true,
                color: ColorTheme.colors.red_core,
                activeColor: ColorTheme.colors.red_core,
                inactiveColor: ColorTheme.colors.red_d1
            }
        ]
    }

    function test_colors(data)
    {
        control.showError = data.showError
        verify(Qt.colorEqual(control.color, data.color))
        verify(Qt.colorEqual(control.activeColor, data.activeColor))
        verify(Qt.colorEqual(control.inactiveColor, data.inactiveColor))
    }

    function test_borderColorFollowsFocus()
    {
        const backgroundRectangle = findById("backgroundRectangle")
        verify(Qt.colorEqual(backgroundRectangle.border.color, control.inactiveColor))

        control.forceActiveFocus()
        tryCompare(control, "activeFocus", true)
        verify(Qt.colorEqual(backgroundRectangle.border.color, control.activeColor))
    }

    function test_disabledIsDimmed()
    {
        compare(control.opacity, 1)

        control.enabled = false
        compare(control.opacity, 0.3)
    }
}
