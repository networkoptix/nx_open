// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Core
import Nx.Controls
import Nx.Mobile.Controls
import Nx.Ui

/**
 * Content of the option selection screen. Hosts `selector.screenDelegate` in a flickable area and
 * forwards `apply()`, `clear()` and the `applyRequested` signal to it. `apply()` also emits
 * `selector.applied`. Opening and closing the screen is up to the host.
 *
 * Every member of the delegate interface is optional:
 *     - `selector` property: receives the current OptionSelector.
 *     - `searchEdit` property: receives the header SearchEdit, the delegate controls its
 *       visibility. Without this property the search field is hidden.
 *     - `viewportHeight` property: receives the height of the visible area, for a delegate which
 *       scrolls its content itself.
 *     - `setValue(value)`: called with the selector value once the delegate is loaded.
 *     - `apply()`: commits the delegate state to the selector.
 *     - `clear()`: resets the selected value.
 *     - `applyRequested` signal: apply immediately and close the screen. Its presence also makes
 *       `closesOnApply` true.
 */
Item
{
    id: optionSelectorItem

    property string title: selector ? selector.descriptionText : ""
    property OptionSelector selector: null

    // Whether the active screen delegate auto-closes on a single-item selection (i.e. emits
    // `applyRequested`), so `reset()` requests the apply as well.
    readonly property bool closesOnApply:
        !!delegateLoader.item && delegateLoader.item.hasOwnProperty("applyRequested")

    // Whether every intermediate value of the selector is applied at once.
    property bool applyImmediately: false

    // Whether the value differs from the default one, so `reset()` changes it.
    readonly property bool canReset: !!selector && !selector.isDefaultValue

    function apply()
    {
        d.callDelegateFunction("apply")
        selector?.applied(selector.value)
    }

    function clear()
    {
        d.callDelegateFunction("clear")
    }

    /** Clears the selected value, and requests the apply if the delegate closes on apply. */
    function reset()
    {
        clear()
        if (closesOnApply)
            applyRequested()
    }

    signal applyRequested

    FocusScope
    {
        anchors.fill: parent

        SearchEdit
        {
            id: searchEdit

            anchors.left: parent.left
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.leftMargin: 20
            anchors.topMargin: LayoutController.hasSidePanels ? 0 : 20
            anchors.rightMargin: 20

            height: 36
            visible: false
        }

        Flickable
        {
            id: flickable

            anchors
            {
                left: parent.left
                top: searchEdit.visible ? searchEdit.bottom : parent.top
                right: parent.right
                bottom: parent.bottom

                topMargin: (searchEdit.visible || !LayoutController.hasSidePanels) ? 20 : 0
                leftMargin: 20
                rightMargin: 20
            }

            contentHeight: delegateLoader.height
            clip: true

            Loader
            {
                id: delegateLoader

                width: flickable.width

                sourceComponent: selector && selector.screenDelegate

                onItemChanged:
                {
                    searchEdit.clear()

                    if (!item)
                        return

                    if (item.hasOwnProperty("searchEdit"))
                        item.searchEdit = searchEdit
                    else
                        searchEdit.visible = false

                    if (item.hasOwnProperty("viewportHeight"))
                        item.viewportHeight = Qt.binding(() => flickable.height)

                    if (item.hasOwnProperty("selector"))
                        item.selector = optionSelectorItem.selector

                    if (item.hasOwnProperty("setValue"))
                        item.setValue(selector.value)

                    if (item.hasOwnProperty("applyRequested"))
                        item.applyRequested.connect(optionSelectorItem.applyRequested)
                }
            }
        }
    }

    Connections
    {
        target: optionSelectorItem.selector
        enabled: optionSelectorItem.applyImmediately

        function onIntermediateValueChanged() { optionSelectorItem.apply() }
    }

    NxObject
    {
        id: d

        function callDelegateFunction(functionName)
        {
            const delegateItem = delegateLoader.item
            if (delegateItem && delegateItem.hasOwnProperty(functionName))
                delegateItem[functionName]()
        }
    }
}
