// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Controls.Switch"

    component: Switch {}
    spiedSignals: ["clicked"]

    function test_clicked()
    {
        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
    }

    function test_clickToggles()
    {
        mouseClick(control)
        tryCompare(control, "checkState", Qt.Checked)

        mouseClick(control)
        tryCompare(control, "checkState", Qt.Unchecked)
    }

    function test_clickDoesNotToggleWithoutToggleOnClick()
    {
        control.toggleOnClick = false

        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", 1)
        tryCompare(control, "checkState", Qt.Unchecked)
    }

    function test_toggle()
    {
        control.toggle()
        compare(control.checkState, Qt.Checked)

        control.toggle()
        compare(control.checkState, Qt.Unchecked)
    }

    function test_toggleFromPartiallyChecked()
    {
        control.checkState = Qt.PartiallyChecked
        control.toggle()
        compare(control.checkState, Qt.Unchecked)
    }

    function test_handlePosition()
    {
        const indicator = control.contentItem
        const handle = findById("handle", indicator)

        // The gap between the handle and the edge of the indicator.
        const gap = handle.x
        verify(gap > 0)

        control.checkState = Qt.Checked
        tryCompare(handle, "x", indicator.width - handle.width - gap)

        control.checkState = Qt.PartiallyChecked
        tryCompare(handle, "x", (indicator.width - handle.width) / 2)

        control.checkState = Qt.Unchecked
        tryCompare(handle, "x", gap)
    }

    function test_checkedLayer()
    {
        const checkedLayer = findById("checkedLayer", control.contentItem)
        compare(checkedLayer.opacity, 0)

        control.checkState = Qt.Checked
        tryCompare(checkedLayer, "opacity", 1)

        control.checkState = Qt.Unchecked
        tryCompare(checkedLayer, "opacity", 0)
    }

    function test_partiallyCheckedKeepsLayer_data()
    {
        return [
            {tag: "from unchecked", checkState: Qt.Unchecked, opacity: 0},
            {tag: "from checked", checkState: Qt.Checked, opacity: 1}
        ]
    }

    function test_partiallyCheckedKeepsLayer(data)
    {
        const indicator = control.contentItem
        const handle = findById("handle", indicator)
        const checkedLayer = findById("checkedLayer", indicator)
        control.checkState = data.checkState
        tryCompare(checkedLayer, "opacity", data.opacity)

        // The handle moves longer than the layer would fade.
        control.checkState = Qt.PartiallyChecked
        tryCompare(handle, "x", (indicator.width - handle.width) / 2)
        compare(checkedLayer.opacity, data.opacity)
    }

    function test_partiallyCheckedHidesMarks()
    {
        const indicator = control.contentItem
        const uncheckedMark = findById("uncheckedindicator", indicator)
        const checkedMark = findById("checkedIndicator", indicator)
        compare(uncheckedMark.visible, true)
        compare(checkedMark.visible, true)

        control.checkState = Qt.PartiallyChecked
        compare(uncheckedMark.visible, false)
        compare(checkedMark.visible, false)
    }

    function test_preloaderIsShownWhenPartiallyChecked()
    {
        const preloader = findById("preloader", control.contentItem)
        compare(preloader.visible, false)

        control.checkState = Qt.PartiallyChecked
        compare(preloader.visible, true)

        // A disabled switch shows no activity.
        control.enabled = false
        compare(preloader.visible, false)
    }

    function test_disabledIsDimmed()
    {
        compare(control.contentItem.opacity, 1)

        control.enabled = false
        compare(control.contentItem.opacity, 0.3)
    }
}
