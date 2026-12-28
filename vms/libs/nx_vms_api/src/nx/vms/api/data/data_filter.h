// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <map>

#include <nx/reflect/enum_instrument.h>

namespace nx::vms::api {

/**%apidoc
 * A kind of the data a Client needs. A section brings its entities with everything the Server
 * stores for them: their attributes, properties and statuses. It does not bring the entities they
 * refer to, e.g. Storages do not bring their Servers.
 */
NX_REFLECTION_ENUM_CLASS(DataFilterSection,

    /**%apidoc
     * Devices, their attributes, types and footage history, the Device resource data. The statuses
     * of the Servers of the Devices come too: a Device is offline while its Server is.
     */
    devices,

    /**%apidoc Servers, their attributes and discovery data. */
    servers,

    storages,

    /**%apidoc
     * Users and their groups. Site settings are the properties of the built-in administrator.
     */
    users,

    layouts,
    videoWalls,
    webPages,
    showreels,

    /**%apidoc Licenses and the SaaS state. */
    licenses,

    /**%apidoc Event rules of rule engines. */
    rules,

    /**%apidoc Analytics Integrations and Engines. */
    analytics)

NX_REFLECTION_ENUM_CLASS(DataFilterScope,
    all,

    /**%apidoc
     * Only the data of the current user: for users, the user, the built-in administrator and the
     * groups the user inherits; for layouts, the shared layouts and the layouts of the user and of
     * the Servers; for showreels, the shared showreels and the showreels of the user. Any other
     * section is sent in whole.
     */
    own)

using DataFilter = std::map<DataFilterSection, DataFilterScope>;

/**
 * Query parameter of the Transaction Bus connection of a Client: the JSON object of the sections
 * of the initial data the Client needs with their scopes, e.g.
 * `{"devices":"all","users":"own"}`.
 *
 * Without the parameter the Server chooses the sections by the peer type and sends the properties
 * and the statuses of all resources. With the parameter the Server sends only the listed sections,
 * and the properties and the statuses only of the resources it sends. So the result differs from
 * the default one even if the sections are the same.
 *
 * The value is checked strictly: the Server rejects the connection with 400 Bad Request, the
 * reason in the body, if the value is not a JSON object of strings, has no section, or has a
 * section or a scope the Server does not know. So a Client sends only the sections and the scopes
 * of the version of the Server; a Server of a version without the parameter ignores it.
 *
 * A Client built on the VMS libraries needs servers, for the Server it is connected to, and users,
 * for the current user and Site settings. The data which is used with other sections: Storages
 * need their Servers, the access rights given by layouts and video walls need layouts and
 * videoWalls, the SaaS state comes with licenses.
 *
 * The transactions which follow the initial data are not filtered.
 */
// TODO: #mmalofeev Apply the filter to the transactions which follow the initial data as well: now
// a resource of a section which is not listed still comes later, e.g. when it is added.
inline constexpr char kDataFilterParam[] = "dataFilter";

} // namespace nx::vms::api
