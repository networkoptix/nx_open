// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import Nx.Controls
import Nx.Ui

/** View screen of the Organization mode. Has no content yet. */
Page
{
    id: organizationScreen

    objectName: "organizationScreen"

    title: windowContext.organizationSessionManager.organizationName

    // TODO: #esobolev Replace with the Resources button when the Organization mode gets its
    // navigation, which has Disconnect.
    leftButtonIcon.source: "image://skin/24x24/Outline/logout.svg?primary=%1"
        .arg(StyleHints.foregroundColorName)

    onLeftButtonClicked: windowContext.organizationSessionManager.logOut()
}
