// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Core
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.MenuItem"

    component: MenuItem { text: "Item" }
    spiedSignals: ["triggered"]

    function test_triggered()
    {
        mouseClick(control)
        tryCompare(signalSpy("triggered"), "count", 1)
    }

    function test_disabledItemCollapses()
    {
        const content = control.contentItem
        compare(content.visible, true)
        compare(content.opacity, 1)

        control.enabled = false
        compare(control.implicitWidth, 0)
        compare(control.implicitHeight, 0)
        compare(content.visible, false)
    }

    function test_showDisabled()
    {
        const content = control.contentItem
        control.showDisabled = true
        control.enabled = false
        verify(control.implicitWidth > 0)
        verify(control.implicitHeight > 0)
        compare(content.visible, true)
        compare(content.opacity, 0.3)
    }

    function test_description()
    {
        const content = control.contentItem
        const descriptionText = findById("descriptionText")
        const heightWithoutDescription = content.implicitHeight
        compare(descriptionText.visible, false)

        control.description = "Description"
        compare(descriptionText.visible, true)
        verify(content.implicitHeight > heightWithoutDescription)
    }

    function test_descriptionText_data()
    {
        return [
            {tag: "enabled", enabled: true, disabledDescription: "Disabled", text: "Description"},
            {tag: "disabled", enabled: false, disabledDescription: "Disabled", text: "Disabled"},
            {
                tag: "disabled, no own description",
                enabled: false,
                disabledDescription: "",
                text: "Description"
            }
        ]
    }

    function test_descriptionText(data)
    {
        control.description = "Description"
        control.disabledDescription = data.disabledDescription
        control.showDisabled = true
        control.enabled = data.enabled
        compare(findById("descriptionText").text, data.text)
    }

    function test_checkedColors()
    {
        const mainText = findById("mainText")
        verify(Qt.colorEqual(control.background.color, ColorTheme.colors.dark14))
        verify(Qt.colorEqual(mainText.color, ColorTheme.colors.light4))

        control.checkable = true
        control.checked = true
        verify(Qt.colorEqual(control.background.color, ColorTheme.colors.brand))
        verify(Qt.colorEqual(mainText.color, ColorTheme.colors.dark1))
    }

    function test_highlightColor()
    {
        const materialEffect = findById("materialEffect")
        verify(Qt.colorEqual(materialEffect.highlightColor, ColorTheme.colors.dark11))

        control.checkable = true
        control.checked = true
        verify(Qt.colorEqual(materialEffect.highlightColor, ColorTheme.colors.brand_core))
    }

    function test_indicator()
    {
        const indicator = control.indicator
        tryCompare(indicator, "status", Image.Ready)

        const widthWithoutIndicator = control.implicitWidth
        compare(indicator.visible, false)

        // A checkable item reserves the place for the indicator and shows it when checked.
        control.checkable = true
        compare(control.showIndicator, true)
        verify(control.implicitWidth > widthWithoutIndicator)
        compare(indicator.visible, false)

        control.checked = true
        compare(indicator.visible, true)
        compare(indicator.x + indicator.width, control.width - control.rightPadding)

        control.showIndicator = false
        compare(indicator.visible, false)
        compare(control.implicitWidth, widthWithoutIndicator)
    }

    function test_icon()
    {
        const icon = findById("icon")
        const content = control.contentItem
        const widthWithoutIcon = content.implicitWidth
        compare(icon.visible, false)

        control.icon.source = "image://skin/20x20/Outline/check.svg"
        tryCompare(icon, "status", Image.Ready)
        compare(icon.visible, true)
        verify(content.implicitWidth > widthWithoutIcon)
    }
}
