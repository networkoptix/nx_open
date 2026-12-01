// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

import nx.vms.client.core

ControlTestCase
{
    id: testCase

    name: "Nx.Items.ObjectBoxesOverlay"

    component: ObjectBoxesOverlay
    {
        width: 200
        height: 100
        analyticsProvider: MediaPlayerAnalyticsProvider {}
        mediaPlayer: null
    }

    function test_implicitSize()
    {
        // No implicit size: the overlay is sized by the video it covers.
        verify(control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_noBoxesWithoutMetadata()
    {
        compare(findById("objectBoxesView").count, 0)
    }
}
