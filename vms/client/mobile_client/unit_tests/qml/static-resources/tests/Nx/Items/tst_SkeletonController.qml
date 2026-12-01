// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    name: "Nx.Items.SkeletonController"

    // The filler crosses such a skeleton in half a second.
    component: SkeletonController { skeletonWidth: 300; fillerWidth: 60; speed: 720 }

    function test_implicitSize()
    {
        verify(!(control instanceof Item))
    }

    function test_fillerCrossesSkeleton()
    {
        verify(control.fillerPosition < control.skeletonWidth)
        tryCompare(control, "fillerPosition", control.skeletonWidth)
    }

    function test_fillerStartsOverAfterPause()
    {
        tryCompare(control, "fillerPosition", control.skeletonWidth)
        tryVerify(() => control.fillerPosition < control.skeletonWidth)
    }
}
