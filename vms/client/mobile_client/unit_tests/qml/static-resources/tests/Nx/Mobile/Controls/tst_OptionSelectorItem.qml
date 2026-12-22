// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Mobile.Controls
import Nx.Test

ControlTestCase
{
    id: test

    property Item delegateItem: null
    property int clearCountOnApplyRequested: -1

    name: "Nx.Mobile.Controls.OptionSelectorItem"

    component: OptionSelectorItem
    {
        width: test.width
        height: test.height
    }

    spiedSignals: ["applyRequested"]

    function test_implicitSize()
    {
        skip("Fills the area given by the host screen")
    }

    function test_setValue()
    {
        control.selector = fullSelector
        compare(delegateItem.receivedValue, "full")

        control.selector = otherFullSelector
        compare(delegateItem.receivedValue, "other")
    }

    function test_apply_data()
    {
        return [
            {tag: "full", selector: fullSelector, expectedCount: 1},
            {tag: "empty", selector: emptySelector, expectedCount: 0},
        ]
    }

    function test_apply(data)
    {
        control.selector = data.selector
        control.apply()
        compare(delegateItem.applyCount, data.expectedCount)
        compare(delegateItem.clearCount, 0)
    }

    function test_applyWithoutSelector()
    {
        // Fails on the warning if the absent selector is accessed.
        control.apply()
    }

    function test_applied_data()
    {
        return [
            {tag: "full", selector: fullSelector, value: "full"},
            {tag: "empty", selector: emptySelector, value: "empty"},
        ]
    }

    function test_applied(data)
    {
        appliedSpy.target = data.selector
        appliedSpy.clear()

        control.selector = data.selector
        control.clear()
        compare(appliedSpy.count, 0)

        control.apply()
        compare(appliedSpy.count, 1)
        compare(appliedSpy.signalArguments[0][0], data.value)
    }

    function test_appliedAfterValueUpdate()
    {
        writingSelector.value = "initial"
        appliedSpy.target = writingSelector
        appliedSpy.clear()

        control.selector = writingSelector
        control.apply()
        compare(appliedSpy.count, 1)
        compare(appliedSpy.signalArguments[0][0], "written")
    }

    function test_clear_data()
    {
        return test_apply_data()
    }

    function test_clear(data)
    {
        control.selector = data.selector
        control.clear()
        compare(delegateItem.clearCount, data.expectedCount)
        compare(delegateItem.applyCount, 0)
    }

    function test_closesOnApply_data()
    {
        return [
            {tag: "full", selector: fullSelector, closesOnApply: true},
            {tag: "empty", selector: emptySelector, closesOnApply: false},
        ]
    }

    function test_closesOnApply(data)
    {
        control.selector = data.selector
        compare(control.closesOnApply, data.closesOnApply)
    }

    function test_applyRequested()
    {
        control.selector = fullSelector
        delegateItem.applyRequested()
        compare(signalSpy("applyRequested").count, 1)
        compare(delegateItem.applyCount, 0)
    }

    function test_reset_data()
    {
        return [
            {tag: "full", selector: fullSelector, clearCount: 1, applyRequestedCount: 1},
            {tag: "empty", selector: emptySelector, clearCount: 0, applyRequestedCount: 0},
        ]
    }

    function test_reset(data)
    {
        clearCountOnApplyRequested = -1
        control.selector = data.selector
        control.reset()

        compare(delegateItem.clearCount, data.clearCount)
        compare(delegateItem.applyCount, 0, "The host applies on the request")
        compare(signalSpy("applyRequested").count, data.applyRequestedCount)
        if (data.applyRequestedCount)
            compare(clearCountOnApplyRequested, 1, "Cleared before the request")
    }

    function test_canReset()
    {
        compare(control.canReset, false, "No selector")

        // A temporary selector, since the assignment breaks its binding of `intermediateValue`.
        const selector =
            createTemporaryObject(selectorComponent, test, {unselectedValue: "initial"})
        control.selector = selector
        compare(control.canReset, false, "The value is the default one")

        selector.intermediateValue = "changed"
        compare(control.canReset, true, "The value differs from the default one")
    }

    function test_applyImmediately_data()
    {
        return [
            {tag: "enabled", enabled: true, applyCount: 1},
            {tag: "disabled", enabled: false, applyCount: 0},
        ]
    }

    function test_applyImmediately(data)
    {
        // A temporary selector, since the assignment breaks its binding of `intermediateValue`.
        const selector = createTemporaryObject(selectorComponent, test)
        appliedSpy.target = selector
        appliedSpy.clear()

        control.applyImmediately = data.enabled
        control.selector = selector
        selector.intermediateValue = "intermediate"

        compare(delegateItem.applyCount, data.applyCount)
        compare(appliedSpy.count, data.applyCount)
    }

    function test_searchEdit_data()
    {
        return [
            {tag: "full", selector: fullSelector, visible: true},
            {tag: "empty", selector: emptySelector, visible: false},
            {tag: "fullThenEmpty", selector: emptySelector, previous: fullSelector,
                visible: false},
        ]
    }

    function test_searchEdit(data)
    {
        const searchEdit = findById("searchEdit")

        if (data.previous)
        {
            control.selector = data.previous
            searchEdit.text = "query"
        }

        control.selector = data.selector
        compare(searchEdit.visible, data.visible)
        compare(searchEdit.text, "")

        if (data.visible)
            compare(delegateItem.searchEdit, searchEdit)
    }

    function test_viewportHeight()
    {
        control.selector = fullSelector
        const height = delegateItem.viewportHeight
        verify(height > 0)

        control.height -= 100
        compare(delegateItem.viewportHeight, height - 100)
    }

    component FullDelegate: Item
    {
        property Item searchEdit: null
        property real viewportHeight: 0
        property var receivedValue
        property int applyCount: 0
        property int clearCount: 0

        signal applyRequested()

        function setValue(value) { receivedValue = value }
        function apply() { ++applyCount }
        function clear() { ++clearCount }

        implicitHeight: 10

        Component.onCompleted: test.delegateItem = this

        Binding
        {
            target: searchEdit
            property: "visible"
            value: true
        }
    }

    // Has none of the optional members of the delegate interface.
    component EmptyDelegate: Item
    {
        // The counters are read by the test, which does not tell the delegates apart.
        readonly property int applyCount: 0
        readonly property int clearCount: 0

        implicitHeight: 10

        Component.onCompleted: test.delegateItem = this
    }

    // Writes the selector value on apply, as the delegates of the real selectors do.
    component WritingDelegate: Item
    {
        property OptionSelector selector: null

        function apply() { selector.value = "written" }

        implicitHeight: 10
    }

    OptionSelector
    {
        id: fullSelector

        value: "full"
        screenDelegate: FullDelegate {}
    }

    OptionSelector
    {
        id: otherFullSelector

        value: "other"
        screenDelegate: FullDelegate {}
    }

    OptionSelector
    {
        id: emptySelector

        value: "empty"
        screenDelegate: EmptyDelegate {}
    }

    OptionSelector
    {
        id: writingSelector

        screenDelegate: WritingDelegate {}
    }

    Component
    {
        id: selectorComponent

        OptionSelector
        {
            value: "initial"
            screenDelegate: FullDelegate {}
        }
    }

    Connections
    {
        target: test.control

        function onApplyRequested()
        {
            test.clearCountOnApplyRequested = test.delegateItem.clearCount
        }
    }

    SignalSpy
    {
        id: appliedSpy

        signalName: "applied"
    }
}
