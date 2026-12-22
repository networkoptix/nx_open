// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Controls.IconButton"

    component: IconButton
    {
        icon.source: "image://skin/24x24/Outline/close.svg?primary=light10"
    }
    spiedSignals: ["pressed", "released", "clicked", "canceled", "pressAndHold"]

    function test_pressed()
    {
        mousePress(control)
        tryCompare(signalSpy("pressed"), "count", 1)

        mouseRelease(control)
    }

    function test_released()
    {
        mouseClick(control)
        tryCompare(signalSpy("released"), "count", 1)
    }

    function test_clicked()
    {
        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_canceled_data()
    {
        return [
            {tag: "before the button", afterButton: false},
            {tag: "after the button", afterButton: true}
        ]
    }

    function test_canceled(data)
    {
        // A point just outside the button.
        const x = data.afterButton ? control.width + 1 : -1
        const y = data.afterButton ? control.height + 1 : -1

        mousePress(control)
        mouseMove(control, x, y)
        mouseRelease(control, x, y)
        tryCompare(signalSpy("canceled"), "count", 1)
        tryCompare(signalSpy("released"), "count", 0)
        tryCompare(signalSpy("clicked"), "count", 0)
    }

    function test_releasedInPaddingClicks()
    {
        // A point between the edge of the button and its touch area.
        const touchArea = control.background
        const x = touchArea.x / 2
        const y = touchArea.y / 2
        verify(x > 0)
        verify(y > 0)

        mousePress(control)
        mouseMove(control, x, y)
        mouseRelease(control, x, y)
        tryCompare(signalSpy("clicked"), "count", 1)
        tryCompare(signalSpy("canceled"), "count", 0)
    }

    function test_pressAndHold()
    {
        mousePress(control)
        tryCompare(signalSpy("pressAndHold"), "count", 1)

        mouseRelease(control)
    }

    function test_down()
    {
        compare(control.down, false)

        mousePress(control)
        tryCompare(control, "down", true)

        mouseMove(control, -10, -10)
        tryCompare(control, "down", false)

        mouseMove(control)
        tryCompare(control, "down", true)

        mouseRelease(control)
        tryCompare(control, "down", false)
    }

    function test_clickTogglesCheckable()
    {
        control.checkable = true
        mouseClick(control)
        tryCompare(control, "checked", true)

        mouseClick(control)
        tryCompare(control, "checked", false)
    }

    function test_clickDoesNotCheckByDefault()
    {
        compare(control.checkable, false)

        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
        tryCompare(control, "checked", false)
    }

    function test_toggle()
    {
        control.toggle()
        compare(control.checked, false)

        control.checkable = true
        control.toggle()
        compare(control.checked, true)

        control.toggle()
        compare(control.checked, false)
    }

    function test_checkedIsResetWhenNotCheckable()
    {
        control.checkable = true
        control.checked = true

        control.checkable = false
        compare(control.checked, false)
    }

    function test_iconColor_data()
    {
        return [
            {tag: "normal", checkable: false, checked: false, color: "#112233"},
            {tag: "checkable", checkable: true, checked: false, color: "#112233"},
            {tag: "checked", checkable: true, checked: true, color: "#445566"},
            {tag: "checked, not checkable", checkable: false, checked: true, color: "#112233"}
        ]
    }

    function test_iconColor(data)
    {
        control.normalIconColor = "#112233"
        control.checkedIconColor = "#445566"
        control.checkable = data.checkable
        control.checked = data.checked
        compare(control.icon.color, data.color)
    }

    function test_dimmed_data()
    {
        return [
            {tag: "enabled", enabled: true, enabledMask: true, opacity: 1},
            {tag: "disabled", enabled: false, enabledMask: true, opacity: 0.3},
            {tag: "masked", enabled: true, enabledMask: false, opacity: 0.3}
        ]
    }

    function test_dimmed(data)
    {
        control.enabled = data.enabled
        control.enabledMask = data.enabledMask
        compare(findById("iconLabel").opacity, data.opacity)
        compare(findById("iconImage").opacity, data.opacity)
    }

    function test_backgroundIsHiddenWhenDown()
    {
        const backgroundRectangle = findById("backgroundRectangle")
        compare(backgroundRectangle.visible, true)

        mousePress(control)
        tryCompare(backgroundRectangle, "visible", false)

        mouseRelease(control)
        tryCompare(backgroundRectangle, "visible", true)
    }

    function test_backgroundColor_data()
    {
        return [
            {tag: "enabled", enabled: true, enabledMask: true, color: "#112233"},
            {tag: "disabled", enabled: false, enabledMask: true, color: "#445566"},
            {tag: "masked", enabled: true, enabledMask: false, color: "#445566"}
        ]
    }

    function test_backgroundColor(data)
    {
        control.backgroundColor = "#112233"
        control.disabledBackgroundColor = "#445566"
        control.enabled = data.enabled
        control.enabledMask = data.enabledMask
        compare(findById("backgroundRectangle").color, data.color)
    }

    function test_checkedBackground()
    {
        const checkedRectangle = findById("checkedRectangle")
        const touchArea = control.background
        compare(checkedRectangle.visible, false)

        // A button which is not checkable does not show the checked state.
        control.checked = true
        compare(checkedRectangle.visible, false)

        control.checkable = true
        compare(checkedRectangle.visible, true)
        compare(checkedRectangle.width, touchArea.width)
        compare(checkedRectangle.height, touchArea.height)

        // The padding is taken from every side.
        control.checkedPadding = 4
        compare(checkedRectangle.width, touchArea.width - 8)
        compare(checkedRectangle.height, touchArea.height - 8)

        control.checked = false
        compare(checkedRectangle.visible, false)
    }

    function test_imageReplacesIcon()
    {
        const iconLabel = findById("iconLabel")
        const iconImage = findById("iconImage")
        compare(iconLabel.visible, true)
        compare(iconImage.visible, false)

        control.imageSource = "image://skin/24x24/Outline/close.svg?primary=light10"
        compare(iconLabel.visible, false)
        compare(iconImage.visible, true)
        tryCompare(iconImage, "status", Image.Ready)
    }

    function test_imageHasIconSize()
    {
        const iconLabel = findById("iconLabel")
        const iconImage = findById("iconImage")
        verify(iconLabel.implicitWidth > 0)
        verify(iconLabel.implicitHeight > 0)

        control.imageSource = "image://skin/64x64/Outline/notfound.svg?primary=light10"
        tryCompare(iconImage, "status", Image.Ready)
        compare(iconImage.width, iconLabel.implicitWidth)
        compare(iconImage.height, iconLabel.implicitHeight)
    }

    function test_imageSourceSizeWithNonSquareIcon()
    {
        const iconImage = findById("iconImage")
        control.icon.width = 32
        control.icon.height = 16

        control.imageSource = "image://skin/64x64/Outline/notfound.svg?primary=light10"
        tryCompare(iconImage, "status", Image.Ready)
        verify(iconImage.height < iconImage.width)
        compare(iconImage.sourceSize.width, iconImage.width)
        compare(iconImage.sourceSize.height, iconImage.height)
    }

    function test_hasIcon()
    {
        compare(control.hasIcon, true)

        control.icon.source = ""
        compare(control.hasIcon, false)
    }

    function test_hasMissingIcon()
    {
        ignoreWarning(/Cannot open: qrc:\/\/\/images\/no_such_image\.png/)
        control.icon.source = "qrc:///images/no_such_image.png"
        compare(control.hasIcon, true)
    }

    function test_compact()
    {
        const content = control.contentItem
        const touchArea = control.background

        // The button is larger than the icon, and the touch area is inside the padding.
        verify(control.padding > 0)
        verify(control.implicitWidth > content.implicitWidth)
        verify(control.implicitHeight > content.implicitHeight)
        compare(touchArea.width, control.availableWidth)
        compare(touchArea.height, control.availableHeight)

        // The button shrinks to the icon, and the touch area stays larger than the button.
        control.compact = true
        compare(control.padding, 0)
        compare(control.implicitWidth, content.implicitWidth)
        compare(control.implicitHeight, content.implicitHeight)
        verify(touchArea.width > control.width)
        verify(touchArea.height > control.height)
    }

    function test_compactIsClickedOutsideButton()
    {
        control.compact = true

        // A point between the edge of the button and the edge of the touch area.
        const touchArea = control.background
        const x = (control.width + touchArea.x + touchArea.width) / 2
        const y = (control.height + touchArea.y + touchArea.height) / 2
        verify(x > control.width)
        verify(y > control.height)

        mouseClick(control, x, y)
        tryCompare(signalSpy("clicked"), "count", 1)
    }
}
