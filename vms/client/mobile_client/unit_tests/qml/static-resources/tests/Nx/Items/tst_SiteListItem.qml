// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Core
import Nx.Items
import Nx.Models
import Nx.Test

ControlTestCase
{
    id: testCase

    name: "Nx.Items.SiteListItem"

    // An empty local id, as SiteList gives to a tile without one.
    component: SiteListItem { x: 100; width: 300; localId: "" }
    spiedSignals: ["clicked", "editClicked"]

    function test_implicitSize()
    {
        // No implicit size: the tile has a fixed height and takes the width of a list cell.
        verify(control.x + control.width <= testCase.width)
        verify(control.height <= testCase.height)
    }

    function test_active_data()
    {
        return [
            {tag: "offline site", properties: site({running: false}), active: false},
            {tag: "online site", properties: site({}), active: true},
            {tag: "folder", properties: {type: OrganizationsModel.Folder}, active: true},
            {tag: "organization", properties: {type: OrganizationsModel.Organization},
                active: true},
        ]
    }

    function test_active(data)
    {
        applyProperties(data.properties)
        compare(control.active, data.active)
    }

    function test_issue_data()
    {
        return [
            {tag: "online site", properties: site({}), text: ""},
            {tag: "offline site", properties: site({running: false}),
                text: "OFFLINE", color: "dark16"},
            {tag: "pending site", properties: site({running: false, pending: true}),
                text: "PENDING", color: "dark16"},
            {tag: "unreachable site", properties: site({reachable: false}),
                text: "UNREACHABLE", color: "dark16"},
            {tag: "new site", properties: site({factorySystem: true}),
                text: "NEW", color: "green_attention"},
            {tag: "site of another customization",
                properties: site({compatible: false, wrongCustomization: true}),
                text: "INCOMPATIBLE", color: "red_core"},
            {tag: "site of another version",
                properties: site({compatible: false, invalidVersion: "5.0.0"}),
                text: "5.0.0", color: "yellow_core"},
            {tag: "suspended site in the list of sites",
                properties: site({isFromSites: true, saasSuspended: true}),
                text: "SUSPENDED", color: "yellow_core"},
            {tag: "shut down site in the list of sites",
                properties: site({isFromSites: true, saasShutDown: true}),
                text: "SHUTDOWN", color: "red_core"},
            {tag: "suspended site in an organization",
                properties: site({saasSuspended: true}), text: ""},
            {tag: "suspended organization",
                properties: organization({saasSuspended: true}),
                text: "SUSPENDED", color: "yellow_core"},
            {tag: "shut down organization",
                properties: organization({saasShutDown: true}),
                text: "SHUTDOWN", color: "red_core"},
            {tag: "suspended organization in the list of sites",
                properties: organization({isFromSites: true, saasSuspended: true}), text: ""},
            {tag: "offline folder", properties: {type: OrganizationsModel.Folder}, text: ""},
            {tag: "suspended is above shut down",
                properties: site({isFromSites: true, saasSuspended: true, saasShutDown: true}),
                text: "SUSPENDED", color: "yellow_core"},
            {tag: "shut down is above new",
                properties: site({isFromSites: true, saasShutDown: true, factorySystem: true}),
                text: "SHUTDOWN", color: "red_core"},
            {tag: "new is above incompatible",
                properties: site(
                    {factorySystem: true, compatible: false, wrongCustomization: true}),
                text: "NEW", color: "green_attention"},
            {tag: "incompatible is above offline",
                properties: site(
                    {running: false, compatible: false, wrongCustomization: true}),
                text: "INCOMPATIBLE", color: "red_core"},
            {tag: "offline is above unreachable",
                properties: site({running: false, reachable: false}),
                text: "OFFLINE", color: "dark16"},
        ]
    }

    function test_issue(data)
    {
        applyProperties(data.properties)

        const issueLabel = findById("issueLabel")
        compare(issueLabel.text, data.text)
        compare(issueLabel.visible, data.text !== "")

        if (data.color)
            verify(Qt.colorEqual(issueLabel.color, ColorTheme.colors[data.color]))
    }

    function test_counter()
    {
        applyProperties(organization({}))

        const counterText = findById("counterText")
        compare(counterText.text, "")

        control.counter = 0
        compare(counterText.text, "0")

        control.counter = 12
        compare(counterText.text, "12")
    }

    function test_counterIsReplacedByIssue()
    {
        applyProperties(organization({counter: 12}))

        const counterText = findById("counterText")
        compare(counterText.visible, true)

        control.running = false
        compare(counterText.visible, false)
    }

    function test_secondaryText_data()
    {
        return [
            {tag: "cloud site", properties: site({}), text: "Owner"},
            {tag: "site without known hosts", properties: site({cloudSystem: false}), text: ""},
            {tag: "folder", properties: {type: OrganizationsModel.Folder}, text: "Text"},
        ]
    }

    function test_secondaryText(data)
    {
        control.ownerDescription = "Owner"
        control.text = "Text"
        applyProperties(data.properties)
        compare(findById("secondaryText").text, data.text)
    }

    function test_secondaryTextColor_data()
    {
        return [
            {tag: "online site", properties: site({}), color: "light15"},
            {tag: "offline site", properties: site({running: false}), color: "dark16"},
            {tag: "folder", properties: {type: OrganizationsModel.Folder}, color: "light4"},
        ]
    }

    function test_secondaryTextColor(data)
    {
        applyProperties(data.properties)
        verify(Qt.colorEqual(findById("secondaryText").color, ColorTheme.colors[data.color]))
    }

    function test_typeIcon_data()
    {
        return [
            {tag: "site", properties: site({}), visible: false},
            {tag: "folder", properties: {type: OrganizationsModel.Folder}, visible: true},
            {tag: "organization", properties: organization({}), visible: true},
            {tag: "channel partner", properties: {type: OrganizationsModel.ChannelPartner},
                visible: true},
        ]
    }

    function test_typeIcon(data)
    {
        applyProperties(data.properties)
        compare(findById("image").visible, data.visible)
    }

    function test_clicked_data()
    {
        return [
            {tag: "online cloud site", cloudSystem: true, running: true, count: 1},
            {tag: "offline cloud site", cloudSystem: true, running: false, count: 0},
            {tag: "online local site", cloudSystem: false, running: true, count: 1},
            {tag: "offline local site", cloudSystem: false, running: false, count: 1},
        ]
    }

    function test_clicked(data)
    {
        control.cloudSystem = data.cloudSystem
        control.running = data.running

        mouseClick(control)
        tryCompare(signalSpy("clicked"), "count", data.count)
    }

    function test_longPress_data()
    {
        return [
            {tag: "edit enabled", editEnabled: true, count: 1},
            {tag: "edit disabled", editEnabled: false, count: 0},
        ]
    }

    function test_longPress(data)
    {
        control.editEnabled = data.editEnabled
        longPressedSpy.target = findById("tapHandler")
        longPressedSpy.clear()

        mousePress(control)
        tryCompare(longPressedSpy, "count", 1)
        tryCompare(signalSpy("editClicked"), "count", data.count)
        mouseRelease(control)
    }

    function test_menuButtonIsShownWithMenu()
    {
        const menuButton = findById("menuButton")
        compare(menuButton.visible, false)

        control.menu = createMenu(/*expandedLayout*/ true)
        compare(menuButton.visible, true)
    }

    function test_highlightedWhileMenuIsAnchored_data()
    {
        return [
            {tag: "menu", expandedLayout: true, highlighted: true},
            {tag: "sheet", expandedLayout: false, highlighted: false},
        ]
    }

    function test_highlightedWhileMenuIsAnchored(data)
    {
        const menu = createMenu(data.expandedLayout)
        control.menu = menu
        compare(control.highlighted, false)

        mouseClick(findById("menuButton"))
        tryCompare(menu, "opened", true)
        tryCompare(control, "highlighted", data.highlighted)

        menu.close()
        tryCompare(menu, "opened", false)
        tryCompare(control, "highlighted", false)
    }

    /** An online cloud site without issues, with the given properties changed. */
    function site(properties)
    {
        // The site is made a cloud one before it gets its type: the address of a local site is
        // the subject of a separate test.
        return Object.assign(
            {cloudSystem: true, type: OrganizationsModel.System, running: true, reachable: true},
            properties)
    }

    /** An organization without issues, with the given properties changed. */
    function organization(properties)
    {
        return Object.assign(
            {type: OrganizationsModel.Organization, running: true, reachable: true},
            properties)
    }

    function applyProperties(properties)
    {
        for (const name in properties)
            control[name] = properties[name]
    }

    function createMenu(expandedLayout)
    {
        const result = createTemporaryObject(menuComponent, testCase)
        verify(!!result, "Component exists")
        result.expandedLayout = expandedLayout
        return result
    }

    Component
    {
        id: menuComponent

        OrganizationMenu { name: "Organization" }
    }

    SignalSpy
    {
        id: longPressedSpy

        signalName: "longPressed"
    }
}
