// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Screens
import Nx.Test

ControlTestCase
{
    id: test

    name: "Nx.Screens.OrganizationScreen"

    component: OrganizationScreen
    {
        width: test.width
        height: test.height
    }

    function test_implicitSize()
    {
        skip("The screen takes its size from the window")
    }

    function test_titleIsOrganizationName()
    {
        windowContext.organizationSessionManager.organizationName = "Organization"
        compare(control.title, "Organization")

        windowContext.organizationSessionManager.organizationName = "Renamed organization"
        compare(control.title, "Renamed organization")
    }

    // The screen is the only one in the stack, as it replaces the others.
    QtObject
    {
        id: stackView

        readonly property int depth: 1
    }
}
