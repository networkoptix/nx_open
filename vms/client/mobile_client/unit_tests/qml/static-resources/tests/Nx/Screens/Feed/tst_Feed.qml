// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtTest

import Nx.Core
import Nx.Items
import Nx.Screens.Feed
import Nx.Test

import nx.vms.client.mobile

ControlTestCase
{
    id: test

    name: "Nx.Screens.Feed.Feed"

    component: Feed
    {
        width: test.width
        height: test.height
        feedState: feedStateStub
        pushManager: pushManagerStub
        organizationsModel: organizations
        rootIndex: organizations.nodeIndex("org")
    }

    readonly property var enabledSites: ["siteA", "siteB", "siteD", "siteF"]

    function prepareMocks()
    {
        feedStateStub.hasOsPermission = true
        feedStateStub.notificationsEnabled = true
        feedStateStub.count = 1
        feedStateStub.enabledSystemIds = idsOf(enabledSites)
        pushManagerStub.lastUsedFilter = PushNotificationFilterModel.All
    }

    function cleanup()
    {
        leftPanel.target = null
    }

    function test_implicitSize()
    {
        skip("Fills the area given by the host screen")
    }

    function test_canOpenFilters_data()
    {
        return [
            {tag: "notifications", available: true},
            {tag: "noOsPermission", hasOsPermission: false, available: false},
            {tag: "notificationsDisabled", notificationsEnabled: false, available: false},
            {tag: "noNotifications", count: 0, available: false},
            {tag: "noNotificationsFiltered", count: 0,
                lastUsedFilter: PushNotificationFilterModel.Unviewed, available: true},
            {tag: "noNotificationsSitesFiltered", count: 0, sites: ["siteA"], available: true},
            {tag: "noNotificationsSearching", count: 0, search: "query", available: true},
        ]
    }

    function test_canOpenFilters(data)
    {
        feedStateStub.hasOsPermission = data.hasOsPermission ?? true
        feedStateStub.notificationsEnabled = data.notificationsEnabled ?? true
        feedStateStub.count = data.count ?? 1
        pushManagerStub.lastUsedFilter = data.lastUsedFilter ?? PushNotificationFilterModel.All

        if (data.sites)
            setSites(data.sites)

        if (data.search)
            findById("search").text = data.search //< Skips the input delay.

        compare(control.canOpenFilters, data.available)

        control.externalFiltersMode = true
        compare(control.externalFilterRootPage, data.available ? findById("filterList") : null)
        compare(control.canOpenFilters, false, "The host shows the pages")
    }

    function test_externalFilterPages_data()
    {
        return [
            // Feed shows the pages itself.
            {tag: "internal", external: false, open: () => openSelector("statusSelector")},
            // The root page is not shown twice.
            {tag: "externalRoot", external: true, open: () => {}, root: "filterList"},
            {tag: "externalSelector", external: true,
                open: () => openExternalSelector("statusSelector"),
                root: "filterList", opened: "filterItem"},
        ]
    }

    function test_externalFilterPages(data)
    {
        control.externalFiltersMode = data.external
        data.open()

        compare(control.externalFilterRootPage, data.root ? findById(data.root) : null)
        compare(control.externalFilterOpenedPage, data.opened ? findById(data.opened) : null)
        compare(control.filterPageOpened, !data.external)
    }

    function test_openFilters_data()
    {
        return [
            {tag: "internal", external: false, opened: true, title: "Filters"},
            {tag: "external", external: true, opened: false, title: "Feed"},
        ]
    }

    function test_openFilters(data)
    {
        control.externalFiltersMode = data.external
        control.openFilters()
        compare(control.filterPageOpened, data.opened)
        compare(control.title, data.title)
        compare(control.canOpenFilters, false)
    }

    function test_back()
    {
        openSelector("statusSelector")
        compare(control.title, "Status")

        control.back()
        compare(control.filterPageOpened, true)
        compare(control.title, "Filters")

        control.back()
        compare(control.filterPageOpened, false)
        compare(control.title, "Feed")
    }

    function test_closeFilters_data()
    {
        return [
            {tag: "closeFilters", close: () => control.closeFilters()},
            {tag: "externalMode", close: () => { control.externalFiltersMode = true }},
        ]
    }

    function test_closeFilters(data)
    {
        openSelector("statusSelector")

        data.close()
        compare(control.filterPageOpened, false)

        control.externalFiltersMode = false
        control.openFilters()
        compare(control.title, "Filters", "The selector is closed as well")
    }

    function test_statusFilter_data()
    {
        return [
            {tag: "unviewed", initial: PushNotificationFilterModel.All, button: "unviewedButton",
                selected: PushNotificationFilterModel.Unviewed, filtered: true},
            {tag: "all", initial: PushNotificationFilterModel.Unviewed, button: "allButton",
                selected: PushNotificationFilterModel.All, filtered: false},
        ]
    }

    function test_statusFilter(data)
    {
        pushManagerStub.lastUsedFilter = data.initial
        openSelector("statusSelector")
        mouseClick(findById(data.button))

        compare(pushManagerStub.lastUsedFilter, data.selected)
        compare(control.filtered, data.filtered)
        compare(control.title, "Filters", "The selector is closed on a click")
    }

    function test_sitesText_data()
    {
        return [
            {tag: "none", sites: [], text: "Any Site"},
            {tag: "knownSite", sites: ["siteA"], text: "Site A"},
            // The plural forms come from the translations, which the tests do not load.
            {tag: "unknownSite", sites: ["siteX"], text: "1 sites"},
            {tag: "severalSites", sites: ["siteA", "siteX"], text: "2 sites"},
        ]
    }

    function test_sitesText(data)
    {
        setSites(data.sites)
        compare(findById("sitesSelector").text, data.text)
    }

    function test_sitesFilter()
    {
        openSelector("sitesSelector")
        compare(control.title, "Sites")
        verify(findById("searchEdit", findById("filterItem")).visible)

        mouseClick(treeRow("siteB"))
        compare(control.filtered, false, "Not applied until the selector is closed")

        control.back()
        compare(sitesFilter(), ["siteB"])
        compare(control.filtered, true)
        compare(control.title, "Filters")
    }

    function test_sitesFilterExternal()
    {
        control.externalFiltersMode = true
        openExternalSelector("sitesSelector")

        mouseClick(treeRow("siteB"))
        compare(sitesFilter(), ["siteB"], "Applied at once while the host shows the pages")

        control.back()
        compare(sitesFilter(), ["siteB"])
        compare(control.externalFilterOpenedPage, null)
    }

    function test_rowAvailable_data()
    {
        return [
            {tag: "folder", row: "folder", available: true},
            {tag: "site", row: "siteB", available: true},
            {tag: "disabledFolder", row: "disabledFolder", available: false},
            {tag: "disabledSite", expand: "folder", row: "siteC", available: false},
            {tag: "searchHit", query: "site b", row: "siteB", available: true},
            {tag: "disabledSearchHit", query: "site c", row: "siteC", available: false},
        ]
    }

    function test_rowAvailable(data)
    {
        const row = showRow(data)
        compare(findById("checkBoxIndicator", row).visible, data.available)
        compare(findById("notificationIndicator", row).visible, !data.available)
    }

    function test_rowCheckState_data()
    {
        return [
            {tag: "site", initial: ["siteB"], row: "siteB", state: Qt.Checked},
            {tag: "otherSite", initial: ["siteA"], row: "siteB", state: Qt.Unchecked},
            {tag: "folder", initial: ["siteA", "siteD"], row: "folder", state: Qt.Checked},
            {tag: "partialFolder", initial: ["siteA"], row: "folder",
                state: Qt.PartiallyChecked},
            {tag: "partialFolderBySubfolder", initial: ["siteD"], row: "folder",
                state: Qt.PartiallyChecked},
            {tag: "subfolder", initial: ["siteD"], expand: "folder", row: "subfolder",
                state: Qt.Checked},
            {tag: "disabledFolder", initial: ["siteA", "siteB", "siteD"], row: "disabledFolder",
                state: Qt.Unchecked},
            {tag: "searchHit", initial: ["siteB"], query: "site b", row: "siteB",
                state: Qt.Checked},
        ]
    }

    function test_rowCheckState(data)
    {
        compare(showRow(data).checkState, data.state)
    }

    function test_clickRow_data()
    {
        return [
            {tag: "site", row: "siteB", selected: ["siteB"], state: Qt.Checked},
            {tag: "selectedSite", initial: ["siteA", "siteB"], row: "siteB",
                selected: ["siteA"], state: Qt.Unchecked},
            {tag: "folder", initial: ["siteB"], row: "folder",
                selected: ["siteA", "siteB", "siteD"], state: Qt.Checked},
            {tag: "selectedFolder", initial: ["siteA", "siteB", "siteD"], row: "folder",
                selected: ["siteB"], state: Qt.Unchecked},
            {tag: "partialFolder", initial: ["siteA"], row: "folder",
                selected: ["siteA", "siteD"], state: Qt.Checked},
            {tag: "siteInFolder", expand: "folder", row: "siteA", selected: ["siteA"],
                state: Qt.Checked},
            {tag: "disabledFolder", row: "disabledFolder", selected: [], state: Qt.Unchecked},
            {tag: "disabledSite", expand: "folder", row: "siteC", selected: [],
                state: Qt.Unchecked},
            {tag: "searchHit", initial: ["siteB"], query: "site d", row: "siteD",
                selected: ["siteB", "siteD"], state: Qt.Checked},
            {tag: "selectedSearchHit", initial: ["siteB", "siteD"], query: "site d",
                row: "siteD", selected: ["siteB"], state: Qt.Unchecked},
            {tag: "disabledSearchHit", query: "site c", row: "siteC", selected: [],
                state: Qt.Unchecked},
        ]
    }

    function test_clickRow(data)
    {
        mouseClick(showRow(data))
        compare(selection(), data.selected)
        compare(treeRow(data.row).checkState, data.state)
    }

    function test_searchRows_data()
    {
        return [
            {tag: "sites", query: "site", rows: ["siteA", "siteB", "siteC", "siteD", "siteE"]},
            {tag: "site", query: "site d", rows: ["siteD"]},
            {tag: "folders", query: "folder", rows: []},
        ]
    }

    function test_searchRows(data)
    {
        openSelector("sitesSelector")
        search(data.query)
        compare(rowNames(), data.rows)
    }

    function test_searchCleared()
    {
        openSelector("sitesSelector")
        search("site d")
        mouseClick(treeRow("siteD"))

        search("")
        compare(treeRow("folder").checkState, Qt.PartiallyChecked)
        compare(treeRow("siteB").checkState, Qt.Unchecked)
    }

    function test_siteDisabledWhileShown()
    {
        openSelector("sitesSelector")
        feedStateStub.enabledSystemIds = idsOf(["siteA", "siteF"])

        compare(findById("notificationIndicator", treeRow("siteB")).visible, true)
        mouseClick(treeRow("folder"))
        compare(selection(), ["siteA"], "Site D is not selected with the folder")
    }

    function test_disabledSitesLeaveFilter_data()
    {
        return [
            {tag: "someSites", enabled: ["siteB"], filter: ["siteB"]},
            {tag: "allSites", enabled: [], filter: []},
        ]
    }

    function test_disabledSitesLeaveFilter(data)
    {
        setSites(["siteA", "siteB"])

        feedStateStub.enabledSystemIds = idsOf(data.enabled)
        compare(sitesFilter(), data.filter)

        feedStateStub.enabledSystemIds = idsOf(enabledSites)
        compare(sitesFilter(), data.filter, "The sites do not come back")
    }

    function test_disabledSitesAreNotApplied()
    {
        setSites(["siteB"])
        openSelector("sitesSelector")
        mouseClick(treeRow("folder"))
        feedStateStub.enabledSystemIds = idsOf(["siteB"])

        control.back()
        compare(sitesFilter(), ["siteB"])
        compare(findById("sitesSelector").text, "Site B")
    }

    function test_availableAction_data()
    {
        return [
            {tag: "filters/default", action: null},
            {tag: "filters/sites", sites: ["siteA"], action: "resetAllAction"},
            {tag: "filters/status", status: PushNotificationFilterModel.Unviewed,
                action: "resetAllAction"},
            {tag: "sites/selected", selector: "sitesSelector", sites: ["siteA"],
                action: "resetAction"},
            {tag: "status/default", selector: "statusSelector", action: null},
            {tag: "status/selected", selector: "statusSelector",
                status: PushNotificationFilterModel.Unviewed, action: "resetAction"},
        ]
    }

    function test_availableAction(data)
    {
        if (data.sites)
            setSites(data.sites)

        if (data.status !== undefined)
            pushManagerStub.lastUsedFilter = data.status

        if (data.selector)
            openSelector(data.selector)
        else
            control.openFilters()

        compare(control.availableAction, data.action ? findById(data.action) : null)
    }

    function test_reset()
    {
        pushManagerStub.lastUsedFilter = PushNotificationFilterModel.Unviewed
        openSelector("statusSelector")

        control.availableAction.trigger()
        compare(pushManagerStub.lastUsedFilter, PushNotificationFilterModel.All)
        compare(control.filtered, false)
        compare(control.title, "Filters", "The selector is closed")
    }

    function test_resetAll()
    {
        setSites(["siteA"])
        pushManagerStub.lastUsedFilter = PushNotificationFilterModel.Unviewed
        control.openFilters()

        control.availableAction.trigger()
        compare(sitesFilter(), [])
        compare(pushManagerStub.lastUsedFilter, PushNotificationFilterModel.All)
        compare(control.filtered, false)
    }

    function test_resetAllWithOpenSelector()
    {
        control.externalFiltersMode = true
        openExternalSelector("sitesSelector")
        mouseClick(treeRow("siteB"))
        compare(sitesFilter(), ["siteB"])

        findById("resetAllAction").trigger()
        compare(control.externalFilterOpenedPage, null, "The selector is closed")

        control.back()
        compare(sitesFilter(), [], "The selector does not bring its value back")
    }

    function test_filtersBecomeUnavailable_data()
    {
        return [
            {tag: "internal", external: false},
            {tag: "external", external: true},
        ]
    }

    function test_filtersBecomeUnavailable(data)
    {
        control.externalFiltersMode = data.external
        if (data.external)
        {
            openExternalSelector("statusSelector")
        }
        else
        {
            openSelector("sitesSelector")
            mouseClick(treeRow("siteB"))
        }

        feedStateStub.notificationsEnabled = false
        compare(control.filterPageOpened, false)
        compare(sitesFilter(), [], "The unconfirmed selection is not applied")

        feedStateStub.notificationsEnabled = true
        if (data.external)
        {
            compare(control.externalFilterOpenedPage, null, "The selector is closed as well")
        }
        else
        {
            compare(control.filterPageOpened, false)
            control.openFilters()
            compare(control.title, "Filters", "The selector is closed as well")
        }
    }

    function test_rootIndexChange()
    {
        setSites(["siteA"])
        openSelector("sitesSelector")

        control.rootIndex = organizations.nodeIndex("otherOrg")
        compare(sitesFilter(), [])
        compare(control.filtered, false)
        compare(control.filterPageOpened, false)

        control.openFilters()
        compare(control.title, "Filters", "The selector is closed as well")
    }

    function test_sitesFilterVisible_data()
    {
        return [
            {tag: "organization", model: organizations, root: organizations.nodeIndex("org"),
                visible: true},
            {tag: "folder", model: organizations, root: organizations.nodeIndex("folder"),
                visible: true},
            {tag: "noModel", model: null, root: organizations.nodeIndex("org"), visible: false},
            {tag: "noRoot", model: organizations, root: NxGlobals.invalidModelIndex(),
                visible: false},
            {tag: "sitesRoot", model: organizations, root: organizations.sitesRoot,
                visible: false},
        ]
    }

    function test_sitesFilterVisible(data)
    {
        control.organizationsModel = data.model
        control.rootIndex = data.root
        control.openFilters()

        compare(findById("sitesSelector").visible, data.visible)
        compare(findById("statusSelector").visible, true)
    }

    function openSelector(selectorId)
    {
        control.openFilters()
        mouseClick(findById(selectorId))
        compare(control.filterPageOpened, true)
    }

    // Places the root page the way the host does, and opens the selector on it.
    function openExternalSelector(selectorId)
    {
        leftPanel.target = control.externalFilterRootPage
        mouseClick(findById(selectorId))
    }

    function idsOf(names)
    {
        return names.map(name => organizations.ids[name] ?? name)
    }

    function namesOf(nodeIds)
    {
        const ids = organizations.ids
        return nodeIds.map(id => Object.keys(ids).find(name => ids[name] === id) ?? id).sort()
    }

    function sitesFilter()
    {
        return namesOf(findById("view").filterModel.cloudSystemIds)
    }

    /** Sets the filter the way a selection of the sites does. */
    function setSites(names)
    {
        findById("view").filterModel.cloudSystemIds = idsOf(names)
    }

    function selection()
    {
        return namesOf(findById("sitesSelector").intermediateValue)
    }

    function tree()
    {
        return findById("tree", findById("sitesSelector"))
    }

    function treeRow(name)
    {
        const view = tree()
        let result = null

        tryVerify(() =>
            {
                for (let row = 0; row < view.rows && !result; ++row)
                {
                    const item = view.itemAtCell(Qt.point(0, row))
                    if (item?.model.systemId === organizations.ids[name])
                        result = item
                }

                return !!result
            },
            1000,
            `No row of ${name}`)

        return result
    }

    function rowNames()
    {
        const view = tree()
        const result = []

        for (let row = 0; row < view.rows; ++row)
        {
            const item = view.itemAtCell(Qt.point(0, row))
            verify(item, `Row ${row} is shown`)
            result.push(item.model.systemId)
        }

        return namesOf(result)
    }

    function expand(name)
    {
        tree().expand(treeRow(name).row)

        // Until then the rows keep their positions, and a click hits another row.
        verify(waitForPolish(tree()))
    }

    function search(text)
    {
        // As in the application, the tree is shown before the search.
        tryVerify(() => tree().rows > 0, 1000, "The tree is shown")

        findById("searchEdit", findById("filterItem")).text = text
        verify(waitForPolish(tree()))
    }

    /** Opens the sites selector with the initial selection, and finds the row in it. */
    function showRow(data)
    {
        setSites(data.initial ?? [])
        openSelector("sitesSelector")

        if (data.expand)
            expand(data.expand)

        if (data.query)
            search(data.query)

        return treeRow(data.row)
    }

    // The way the left panel of FeedScreen shows the first page, see Panel.
    ProxyItem
    {
        id: leftPanel

        anchors.fill: parent
        z: 1 //< Above `control`, which is created later and would take the clicks.
    }

    // The way SidePanelPopup of FeedScreen shows the opened page.
    ProxyItem
    {
        anchors.fill: parent
        z: 2

        target: test.control?.externalFilterOpenedPage ?? null
    }

    QtObject
    {
        id: feedStateStub

        property bool hasOsPermission: true
        property bool notificationsEnabled: true
        property int count: 1
        readonly property var notifications: emptyNotifications.notifications
        property var cloudSystemIds: test.idsOf(["siteA", "siteB"])
        property var enabledSystemIds: test.idsOf(test.enabledSites)

        function update() {}
        function setViewed(id, value) {}
    }

    QtObject
    {
        id: pushManagerStub

        property int lastUsedFilter: PushNotificationFilterModel.All
    }

    // Provides the empty list of the type FeedView expects.
    PushNotificationModel
    {
        id: emptyNotifications
    }

    OrganizationsModelMock
    {
        id: organizations

        readonly property var ids: ({
            org: uuid(1),
            folder: uuid(2),
            subfolder: uuid(3),
            disabledFolder: uuid(4),
            otherOrg: uuid(5),
            siteA: uuid(10),
            siteB: uuid(11),
            siteC: uuid(12),
            siteD: uuid(13),
            siteE: uuid(14),
            siteF: uuid(15),
        })

        function uuid(number)
        {
            return `00000000-0000-0000-0000-${String(number).padStart(12, "0")}`
        }

        function nodeIndex(name)
        {
            return indexFromNodeId(NxGlobals.uuid(ids[name]))
        }

        Component.onCompleted:
        {
            setOrganizations([
                {
                    organization: {id: ids.org, name: "Org"},
                    structure: [
                        {id: ids.folder, name: "Folder", children: [
                            {id: ids.subfolder, name: "Subfolder",
                                parentId: ids.folder},
                        ]},
                        {id: ids.disabledFolder, name: "Disabled Folder"},
                    ],
                    systems: [
                        {systemId: ids.siteD, name: "Site D", groupId: ids.subfolder},
                        {systemId: ids.siteA, name: "Site A", groupId: ids.folder},
                        {systemId: ids.siteC, name: "Site C", groupId: ids.folder},
                        {systemId: ids.siteE, name: "Site E", groupId: ids.disabledFolder},
                        {systemId: ids.siteB, name: "Site B"},
                    ],
                },
                {
                    organization: {id: ids.otherOrg, name: "Other Org"},
                    systems: [{systemId: ids.siteF, name: "Site F"}],
                },
            ])
        }
    }
}
