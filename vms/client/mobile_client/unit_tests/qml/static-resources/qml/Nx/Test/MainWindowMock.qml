// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Mobile.Controls

/**
 * Mock of the application main window, available in QML as `mainWindow`.
 *
 * Has only what the tested components use. A new member must have the name and the type it has
 * in main.qml, and it is restored in reset().
 *
 * Unlike WindowContextMock, no test compares the mock with main.qml, so a member which is renamed
 * or removed there must be changed here by hand.
 */
QtObject
{
    // The item which fills the window. ControlTestCase sets it to itself.
    property Item contentItem: null

    // The size of the window. ControlTestCase sets it to its own size.
    property int width: 0
    property int height: 0

    // UiContainer sets it to the background color of the current screen.
    property color color: "transparent"

    // A test sets it when the tested component shows banners.
    property WindowBanner banner: null

    signal backHandlerCalled()

    /** Only reports the call, for SignalSpy. */
    function backHandler()
    {
        backHandlerCalled()
    }

    function reset()
    {
        contentItem = null
        width = 0
        height = 0
        color = "transparent"
        banner = null
    }
}
