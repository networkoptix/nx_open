// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick 2.6
import QtQuick.Controls 2.4

StackView
{
    id: stackView

    function pushScreen(url: url, properties: variant) : QtObject
    {
        return push(url, properties, StackView.Immediate)
    }

    onBusyChanged:
    {
        if (!busy && currentItem)
            currentItem.forceActiveFocus()
    }

    replaceEnter: null
    replaceExit: null
    pushEnter: null
    pushExit: null
    popEnter: null
    popExit: null
}
