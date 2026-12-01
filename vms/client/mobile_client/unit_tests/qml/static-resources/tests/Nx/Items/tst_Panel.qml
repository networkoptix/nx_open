// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Test

ControlTestCase
{
    name: "Nx.Items.Panel"

    component: Panel { height: 300 }

    function test_headerVisibility_data()
    {
        return [
            {tag: "interactive", interactive: true, title: "", visible: true},
            {tag: "interactive with title", interactive: true, title: "Title", visible: true},
            {tag: "title only", interactive: false, title: "Title", visible: true},
            {tag: "nothing to show", interactive: false, title: "", visible: false},
        ]
    }

    function test_headerVisibility(data)
    {
        control.interactive = data.interactive
        control.title = data.title
        compare(control.header.visible, data.visible)
    }
}
