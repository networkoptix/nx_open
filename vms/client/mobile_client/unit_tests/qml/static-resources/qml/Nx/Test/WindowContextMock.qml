// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQml

import Nx.Mobile

/**
 * Mock of the application window context, available in QML as `windowContext`.
 *
 * Has only what the tested components use. A new member must have the name and the type it has in
 * the application (checked by tst_WindowContextMock.qml), a writable one is restored in reset().
 */
QtObject
{
    readonly property QtObject deprecatedUiController: QtObject
    {
        property int currentScreen: Controller.UnknownScreen

        // Null, since C++ does not take a mock object where it expects the real type.
        property QtObject resource: null

        signal connectToServerScreenRequested(
            string host, string user, string password, string operationId)
        signal resourcesScreenRequested(var filterIds)
        signal videoScreenRequested(var cameraResource, var timestamp)
        signal sessionsScreenRequested()
        signal genericError(string title, string errorText)
        signal twoFactorAuthError(string title, string errorText)

        // Only report the calls, the screens are not requested.
        signal openSessionsScreenCalled()

        function openSessionsScreen()
        {
            openSessionsScreenCalled()
        }
    }

    // Replaceable, since C++ does not take a mock object where it expects the real type: a test of
    // a component which passes the object to C++ sets null here.
    property QtObject mainSystemContext: defaults.mainSystemContext
    property QtObject sessionManager: defaults.sessionManager

    /** The objects of the replaceable members. Not a member of the window context. */
    readonly property QtObject defaults: QtObject
    {
        readonly property QtObject mainSystemContext: QtObject
        {
            property bool hasSearchObjectsPermission: false
            property bool hasViewBookmarksPermission: false

            readonly property QtObject featureAccess: QtObject
            {
                property bool canUseDeployByQrFeature: false
            }

            readonly property QtObject userWatcher: QtObject
            {
                property string userFullName
            }
        }

        // Functions only report the call, for SignalSpy.
        readonly property QtObject sessionManager: QtObject
        {
            property bool hasActiveSession: false
            property bool hasReconnectingSession: false
            property bool hasSession: false
            property bool hasConnectingSession: false
            property bool hasAwaitingResourcesSession: false
            property bool hasConnectedSession: false
            property bool isCloudSession: false
            property string systemName

            signal sessionStartedSuccessfully()
            signal sessionRestored()
            signal stopSessionByUserCalled()

            function stopSessionByUser()
            {
                stopSessionByUserCalled()
            }
        }
    }

    // Functions only report the call, for SignalSpy.
    readonly property QtObject organizationSessionManager: QtObject
    {
        property bool active: false
        property string organizationName
        property bool loaded: false

        // Null, since C++ does not take a mock object where it expects the real type.
        readonly property QtObject structureWatcher: null

        // Not emitted on the property changes, which a test does before emitting it.
        signal organizationChanged()
        signal sessionEnded(int reason)
        signal logOutCalled()

        function logOut()
        {
            logOutCalled()
        }
    }

    readonly property QtObject ui: QtObject
    {
        readonly property QtObject measurements: QtObject
        {
            property int androidKeyboardHeight: 0
            property int deviceStatusBarHeight: 0

            function getMaxTextureSize()
            {
                return 4096
            }
        }

        // Functions only report the call, for SignalSpy.
        readonly property QtObject windowHelpers: QtObject
        {
            signal enterFullscreenCalled()
            signal exitFullscreenCalled()
            signal setScreenOrientationCalled(int orientation)
            signal releaseScreenOrientationCalled(int orientation)
            signal setGestureExclusionAreaCalled(int y, int height)
            signal setKeepScreenOnCalled(bool keepScreenOn)

            function enterFullscreen()
            {
                enterFullscreenCalled()
            }

            function exitFullscreen()
            {
                exitFullscreenCalled()
            }

            function setScreenOrientation(orientation)
            {
                setScreenOrientationCalled(orientation)
            }

            function releaseScreenOrientation(orientation)
            {
                releaseScreenOrientationCalled(orientation)
            }

            function setGestureExclusionArea(y, height)
            {
                setGestureExclusionAreaCalled(y, height)
            }

            function setKeepScreenOn(keepScreenOn)
            {
                setKeepScreenOnCalled(keepScreenOn)
            }
        }
    }

    function reset()
    {
        deprecatedUiController.currentScreen = Controller.UnknownScreen
        deprecatedUiController.resource = null
        mainSystemContext = defaults.mainSystemContext
        mainSystemContext.hasSearchObjectsPermission = false
        mainSystemContext.hasViewBookmarksPermission = false
        mainSystemContext.featureAccess.canUseDeployByQrFeature = false
        mainSystemContext.userWatcher.userFullName = ""
        organizationSessionManager.active = false
        organizationSessionManager.organizationName = ""
        organizationSessionManager.loaded = false
        sessionManager = defaults.sessionManager
        sessionManager.hasActiveSession = false
        sessionManager.hasReconnectingSession = false
        sessionManager.hasSession = false
        sessionManager.hasConnectingSession = false
        sessionManager.hasAwaitingResourcesSession = false
        sessionManager.hasConnectedSession = false
        sessionManager.isCloudSession = false
        sessionManager.systemName = ""
        ui.measurements.androidKeyboardHeight = 0
        ui.measurements.deviceStatusBarHeight = 0
    }
}
