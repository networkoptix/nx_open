// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test
import Nx.Ui

ControlTestCase
{
    id: testCase

    name: "Nx.Items.Preview"

    component: Preview { width: 320; height: 300; title: "Camera" }
    spiedSignals: ["previous", "next", "showOnCamera"]

    // The component passes these objects to C++, which does not take the mock ones.
    function prepareMocks()
    {
        windowContext.mainSystemContext = null
        windowContext.sessionManager = null
    }

    function cleanup()
    {
        LayoutController.exitFullscreen()
    }

    function test_implicitSize()
    {
        // No implicit size: the height is asked with preferredHeight() and heightForWidth().
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_buttonSignal_data()
    {
        return [
            {tag: "previous", buttonId: "previousButton", signalName: "previous"},
            {tag: "next", buttonId: "nextButton", signalName: "next"},
            {tag: "show on camera", buttonId: "showOnCameraButton", signalName: "showOnCamera"},
        ]
    }

    function test_buttonSignal(data)
    {
        verify(waitForPolish(Window.window))

        mouseClick(findById(data.buttonId))
        tryCompare(signalSpy(data.signalName), "count", 1)
    }

    function test_navigationIsDisabledAtEnds_data()
    {
        return [
            {tag: "first", property: "hasPrevious", buttonId: "previousButton"},
            {tag: "last", property: "hasNext", buttonId: "nextButton"},
        ]
    }

    function test_navigationIsDisabledAtEnds(data)
    {
        const button = findById(data.buttonId)
        compare(button.enabled, true)

        control[data.property] = false
        compare(button.enabled, false)
    }

    function test_repeatIsEnabledForAvailableData_data()
    {
        return [
            {tag: "available", dataState: Preview.DataState.Available, enabled: true},
            {tag: "checking", dataState: Preview.DataState.Checking, enabled: false},
            {tag: "no data", dataState: Preview.DataState.NoData, enabled: false},
        ]
    }

    function test_repeatIsEnabledForAvailableData(data)
    {
        control.dataState = data.dataState
        compare(findById("repeatButton").enabled, data.enabled)
    }

    function test_gestureExclusionArea()
    {
        exclusionAreaSpy.target = windowContext.ui.windowHelpers
        exclusionAreaSpy.clear()

        // The area of the position slider, as its top and its height.
        control.gestureExclusionEnabled = true
        compare(exclusionAreaSpy.count, 1)
        verify(exclusionAreaSpy.signalArguments[0][0] > 0)
        verify(exclusionAreaSpy.signalArguments[0][1] > 0)

        control.gestureExclusionEnabled = false
        compare(exclusionAreaSpy.count, 2)
        compare(exclusionAreaSpy.signalArguments[1][0], 0)
        compare(exclusionAreaSpy.signalArguments[1][1], 0)
    }

    function test_preferredHeightIsLimitedByHalfOfAvailable()
    {
        const unlimitedHeight = control.preferredHeight(100000)
        verify(unlimitedHeight > control.controlsHeight)
        compare(control.preferredHeight(unlimitedHeight * 4), unlimitedHeight)
        compare(control.preferredHeight(unlimitedHeight), unlimitedHeight / 2)
    }

    function test_noControlsHeightInFullscreen()
    {
        verify(control.controlsHeight > 0)

        LayoutController.enterFullscreen()
        compare(control.controlsHeight, 0)

        LayoutController.exitFullscreen()
        verify(control.controlsHeight > 0)
    }

    function test_heightForWidthIncludesControls()
    {
        const height = control.heightForWidth(control.width)

        LayoutController.enterFullscreen()
        verify(control.heightForWidth(control.width) < height)
    }

    SignalSpy
    {
        id: exclusionAreaSpy

        signalName: "setGestureExclusionAreaCalled"
    }
}
