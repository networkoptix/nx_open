// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Items.Skeleton"

    component: Skeleton { width: 200; height: 40 }

    function test_implicitSize()
    {
        // No implicit size: the item is sized by its parent.
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_defaultControllerIsCreated()
    {
        verify(control.controller !== null)
    }

    function test_givenControllerIsKept()
    {
        const skeleton = createTemporaryObject(component, testCase, {controller: sharedController})
        verify(!!skeleton, "Component exists")
        compare(skeleton.controller, sharedController)
    }

    function test_fillerIsCollapsedWithoutController()
    {
        const filler = findById("filler")
        verify(filler.width > 0)

        control.controller = null
        compare(filler.width, 0)
        compare(filler.x, 0)
    }

    SkeletonController
    {
        id: sharedController
    }
}
