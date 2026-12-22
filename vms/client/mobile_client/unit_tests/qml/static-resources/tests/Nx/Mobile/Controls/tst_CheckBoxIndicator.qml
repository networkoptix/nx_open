// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Mobile.Controls
import Nx.Test

ControlTestCase
{
    name: "Nx.Mobile.Controls.CheckBoxIndicator"

    component: CheckBoxIndicator {}

    function test_checkState_data()
    {
        return [
            {tag: "unchecked", checkState: Qt.Unchecked, iconVisible: false},
            {tag: "checked", checkState: Qt.Checked, iconVisible: true},
            {tag: "partiallyChecked", checkState: Qt.PartiallyChecked, iconVisible: true},
        ]
    }

    function test_checkState(data)
    {
        control.checkState = data.checkState

        const icon = findById("icon")
        compare(icon.visible, data.iconVisible)
        if (data.iconVisible)
            tryCompare(icon, "status", Image.Ready, /*timeout*/ 5000)
    }
}
