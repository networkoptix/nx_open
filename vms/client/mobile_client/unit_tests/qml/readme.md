# Mobile client QML tests

// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

[Qt Quick Test](https://doc.qt.io/qt-6/qtquicktest-index.html) tests, built into
`mobile_client_qml_ut` and run by CTest like any other `*_ut` target.

## Writing a test

For a test of a single control, `ControlTestCase` from `Nx.Test` can be used, see `tst_Banner.qml`.

Note: `appContext` in the unit tests mode, the client QML modules and the `image://skin/` image
provider are available.

Note: `windowContext` is a mock, `WindowContextMock` from `Nx.Test`: the real one does not exist in
the unit tests mode. It has only what the tested components use, so a component which needs more
fails with a warning until the member is added to the mock. A test sets its properties directly,
and `ControlTestCase` resets them before every test function. `tst_WindowContextMock.qml` fails
when the mock has a member which the `WindowContext` class does not have: another name, another
type or another number of parameters.

Note: C++ does not take a mock object where it expects the real type: a binding which assigns it
to a C++ property or passes it to a C++ function fails with a warning. The test of such a component
sets `windowContext.sessionManager` or `windowContext.mainSystemContext` to null in
`prepareMocks()`, which `ControlTestCase` calls before it creates the component, see
`tst_Preview.qml`. What the C++ object does with the real one stays untested.

Note: a C++ mock derived from the real type is taken where the real type is expected. Such mocks
are registered in `Nx.Test` from `src/`: `ChunkProviderMock` is a `ChunkProvider` with the archive
set by a test, `archiveStartMs`, instead of loaded for a camera, see `tst_DataTimeline.qml`.

Note: `mainWindow` is a mock too, `MainWindowMock` from `Nx.Test`: main.qml is not loaded in the
unit tests mode. `ControlTestCase` resets it before every test function and sets its `contentItem`
to itself and its `width` and `height` to its own size. A test of a component which shows banners
sets `mainWindow.banner`. Unlike
`WindowContextMock`, no test compares this mock with main.qml: when a member of the main window is
renamed or removed, the mock must be changed by hand, otherwise the tests keep passing while the
component fails in the application.

Note: `cloudUserProfileWatcher` is a mock as well, `CloudUserProfileWatcherMock` from `Nx.Test`: in
the application it is an object of main.qml. `ControlTestCase` resets it before every test
function. `tst_CloudUserProfileWatcherMock.qml` compares its members with the
`CloudUserProfileWatcher` class, but not its name with the id in main.qml.

Note: Settings are shared by all test files and some persist between runs, so a test restores the
ones it changes in `cleanup()`.

Note: A long press takes 50 ms (`QmlTestSetup` sets `mousePressAndHoldInterval`), so a press which
is held while the test waits becomes a long press. A test of a long press waits for its effect
(`tryCompare`, `tryVerify`) and never for a time.

Note: A component with a C++ object which takes the window context from QML (a class derived
from `WindowContextAware`) cannot be tested: the object gets the mock instead of the
`WindowContext`, so its creation fails an `NX_ASSERT` or crashes. The `InteractiveItem` attached
type is the exception: the tests replace it with `InteractiveItemType`, which has a registry of
its own.

## Running

```
<build-dir>/bin/mobile_client_qml_ut
```

- `Nx.Mobile.Controls.Banner::test_shown` runs a single function.
- `-platform cocoa` (or `windows`, `xcb`) shows real windows instead of `offscreen`.

To run the tests and the client QML from the source tree without rebuilding, run from this
directory:

```
QML_IMPORT_PATH=../../static-resources/qml:static-resources/qml \
    <build-dir>/bin/mobile_client_qml_ut -input static-resources/tests
```
