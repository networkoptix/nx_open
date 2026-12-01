// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Items
import Nx.Models
import Nx.Test

import nx.vms.client.core

ControlTestCase
{
    id: testCase

    name: "Nx.Items.SessionCredentialsEditor"

    component: SessionCredentialsEditor
    {
        hostsModel: SystemHostsModel {}
        authDataModel: AuthenticationDataModel {}
    }

    spiedSignals: ["accepted", "changed"]

    // SystemHostsModel stays empty in the unit tests mode, so the hosts are given by another C++
    // model, which has no `count` property either.
    LinearizationListModel
    {
        id: hostsModel

        sourceModel: ListModel
        {
            id: hosts
        }
    }

    function init()
    {
        hosts.clear()
        initBase()
    }

    function test_chooseHostButtonIsShownForSeveralHosts()
    {
        const button = findById("chooseHostButton")
        compare(button.visible, false)

        control.hostsModel = hostsModel
        compare(button.visible, false)

        hosts.append({display: "first.example.com"})
        compare(button.visible, false)

        hosts.append({display: "second.example.com"})
        compare(button.visible, true)

        hosts.remove(0)
        compare(button.visible, false)
    }

    function test_hostIsChosenInDialog()
    {
        hosts.append({display: "first.example.com"})
        hosts.append({display: "second.example.com"})
        control.hostsModel = hostsModel

        mouseClick(findById("chooseHostButton"))

        const dialog = findById("hostSelectionDialog")
        tryCompare(dialog, "opened", true)

        const item = findById("repeater", dialog).itemAt(1)
        verify(item, "Dialog item exists")
        mouseClick(item)
        compare(control.address, "second.example.com")
        tryCompare(dialog, "visible", false)
    }

    function test_changed_data()
    {
        return [
            {tag: "address", property: "address"},
            {tag: "login", property: "login"},
            {tag: "password", property: "password"},
        ]
    }

    function test_changed(data)
    {
        control[data.property] = "text"
        compare(signalSpy("changed").count, 1)
    }

    function test_enterMovesFocusToNextField_data()
    {
        return [
            {tag: "address", fieldId: "addressField", nextFieldId: "loginField"},
            {tag: "login", fieldId: "loginField", nextFieldId: "passwordField"},
        ]
    }

    function test_enterMovesFocusToNextField(data)
    {
        const field = findById(data.fieldId)
        field.forceActiveFocus()
        verify(field.activeFocus)

        keyClick(Qt.Key_Return)
        tryCompare(findById(data.nextFieldId), "activeFocus", true)
        compare(signalSpy("accepted").count, 0)
    }

    function test_acceptedByEnterInPasswordField()
    {
        const passwordField = findById("passwordField")
        passwordField.forceActiveFocus()
        verify(passwordField.activeFocus)

        keyClick(Qt.Key_Return)
        tryCompare(signalSpy("accepted"), "count", 1)
    }

    function test_focusAddressField()
    {
        control.focusAddressField()
        compare(findById("addressField").activeFocus, true)
    }

    function test_focusCredentialsField_data()
    {
        return [
            {tag: "no login", login: "", fieldId: "loginField"},
            {tag: "spaces instead of login", login: "   ", fieldId: "loginField"},
            {tag: "login", login: "admin", fieldId: "passwordField"},
        ]
    }

    function test_focusCredentialsField(data)
    {
        control.login = data.login
        control.focusCredentialsField()
        compare(findById(data.fieldId).activeFocus, true)
    }

    function test_errorIsHiddenWhenFieldGetsFocus_data()
    {
        return [
            {tag: "address", property: "displayAddressError", fieldId: "addressField"},
            {tag: "login", property: "displayLoginError", fieldId: "loginField"},
            {tag: "password", property: "displayPasswordError", fieldId: "passwordField"},
        ]
    }

    function test_errorIsHiddenWhenFieldGetsFocus(data)
    {
        control[data.property] = true

        const field = findById(data.fieldId)
        field.forceActiveFocus()
        verify(field.activeFocus)
        compare(control[data.property], false)
    }

    function test_errorTextOpensWarning_data()
    {
        return [
            {tag: "address", property: "addressErrorText", panelId: "addressErrorPanel"},
            {tag: "login", property: "loginErrorText", panelId: "loginErrorPanel"},
            {tag: "password", property: "passwordErrorText", panelId: "passwordErrorPanel"},
        ]
    }

    function test_errorTextOpensWarning(data)
    {
        const panel = findById(data.panelId)
        compare(panel.opened, false)

        control[data.property] = "Error"
        compare(panel.opened, true)

        control[data.property] = ""
        compare(panel.opened, false)
    }

    function test_passwordErrorIsDisplayedFromStart()
    {
        compare(control.displayPasswordError, false)

        const editor = createTemporaryObject(
            component, testCase, {passwordErrorText: "Wrong password"})
        verify(!!editor, "Component exists")
        compare(editor.displayPasswordError, true)
    }
}
