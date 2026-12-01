// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    name: "Nx.Items.GradientShadow"

    component: GradientShadow {}

    function test_opacity_data()
    {
        return [
            {tag: "no fade zone", fadeZone: 0, distance: 0, opacity: 1},
            {tag: "before the edge", fadeZone: 100, distance: -50, opacity: 0},
            {tag: "at the edge", fadeZone: 100, distance: 0, opacity: 0},
            {tag: "inside the fade zone", fadeZone: 100, distance: 25, opacity: 0.25},
            {tag: "at the end of the fade zone", fadeZone: 100, distance: 100, opacity: 1},
            {tag: "beyond the fade zone", fadeZone: 100, distance: 250, opacity: 1},
        ]
    }

    function test_opacity(data)
    {
        control.fadeZone = data.fadeZone
        control.distance = data.distance
        compare(control.opacity, data.opacity)
        compare(control.visible, data.opacity > 0)
    }

    function test_gradientDoesNotExceedHeight()
    {
        const shadow = findById("shadow")

        control.height = 40
        compare(shadow.height, 40)

        control.height = 400
        verify(shadow.height < 400)
    }
}
