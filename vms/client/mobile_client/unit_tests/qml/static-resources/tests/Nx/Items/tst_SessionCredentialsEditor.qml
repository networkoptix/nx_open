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

    function init()
    {
        hosts.clear()
        users.clear()
        initBase()
    }

    /** The dialogs of the editor: each one chooses the text of its field. */
    function dialogs()
    {
        return [
            {
                tag: "host",
                rows: hosts,
                modelProperty: "hostsModel",
                model: hostsModel,
                buttonId: "chooseHostButton",
                dialogId: "hostSelectionDialog",
                property: "address",
                values: ["first.example.com", "second.example.com"]
            },
            {
                tag: "user",
                rows: users,
                modelProperty: "authDataModel",
                model: users,
                buttonId: "chooseUserButton",
                dialogId: "userSelectionDialog",
                property: "login",
                values: ["first", "second"]
            }
        ]
    }

    function fillModel(data)
    {
        for (const value of data.values)
            data.rows.append({display: value})

        control[data.modelProperty] = data.model
    }

    function openDialog(data)
    {
        mouseClick(findById(data.buttonId))

        const dialog = findById(data.dialogId)
        tryCompare(dialog, "opened", true)
        return dialog
    }

    function chooseInDialog(data, row)
    {
        const dialog = openDialog(data)
        const item = findById("repeater", dialog).itemAt(row)
        verify(item, "Dialog item exists")
        mouseClick(item)
        tryCompare(dialog, "visible", false)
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

    function test_itemIsChosenInDialog_data()
    {
        return dialogs()
    }

    function test_itemIsChosenInDialog(data)
    {
        fillModel(data)

        chooseInDialog(data, 1)
        compare(control[data.property], data.values[1])
    }

    function test_itemIsChosenAgainAfterEdit_data()
    {
        return dialogs()
    }

    function test_itemIsChosenAgainAfterEdit(data)
    {
        fillModel(data)
        chooseInDialog(data, 0)
        compare(control[data.property], data.values[0])

        // The field is edited by hand, and then the same item is chosen once more.
        control[data.property] = "typed by hand"
        chooseInDialog(data, 0)
        compare(control[data.property], data.values[0])
    }

    function test_dialogMarksTextOfField_data()
    {
        return dialogs()
    }

    function test_dialogMarksTextOfField(data)
    {
        fillModel(data)
        chooseInDialog(data, 0)

        // The dialog marks the text typed into the field, not the item chosen in it before.
        control[data.property] = data.values[1]

        const repeater = findById("repeater", openDialog(data))
        compare(repeater.itemAt(0).active, false)
        compare(repeater.itemAt(1).active, true)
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

    // AuthenticationDataModel cannot be filled from QML either.
    ListModel
    {
        id: users

        readonly property bool hasSavedCredentials: false
    }
}
