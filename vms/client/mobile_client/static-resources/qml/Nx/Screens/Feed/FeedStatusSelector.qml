// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

import Nx.Controls
import Nx.Mobile.Controls

import nx.vms.client.mobile

OptionSelector
{
    id: control

    descriptionText: qsTr("Status")
    unselectedValue: PushNotificationFilterModel.All
    unselectedTextValue: valueToTextFunc(unselectedValue)

    valueToTextFunc: (value) => value === PushNotificationFilterModel.All
        ? qsTr("Any Status")
        : qsTr("Unviewed")

    screenDelegate: Column
    {
        id: content

        property int selectedFilter: PushNotificationFilterModel.All

        spacing: 4

        signal applyRequested()

        function setValue(value)
        {
            selectedFilter = value
        }

        function apply()
        {
            control.value = selectedFilter
        }

        function clear()
        {
            selectedFilter = PushNotificationFilterModel.All
        }

        function select(filter)
        {
            selectedFilter = filter
            applyRequested()
        }

        Binding
        {
            target: control
            property: "intermediateValue"
            value: content.selectedFilter
        }

        StatusButton
        {
            id: unviewedButton

            text: qsTr("Unviewed")
            checked: content.selectedFilter === PushNotificationFilterModel.Unviewed

            onClicked: content.select(PushNotificationFilterModel.Unviewed)
        }

        StatusButton
        {
            id: allButton

            text: qsTr("All")
            checked: content.selectedFilter === PushNotificationFilterModel.All

            onClicked: content.select(PushNotificationFilterModel.All)
        }
    }

    component StatusButton: StyledRadioButton
    {
        width: (parent && parent.width) ?? 0
        height: 56
        backgroundRadius: 8
        indicator: null
        checkable: false
    }
}
