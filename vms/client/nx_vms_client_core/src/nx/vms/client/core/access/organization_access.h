// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <algorithm>
#include <ranges>

#include <nx/utils/uuid.h>
#include <nx/vms/client/core/network/cloud_api.h>

namespace nx::vms::client::core {

/**
 * Whether the channel partner is available to the user. An unavailable one is not shown, and
 * neither are its organizations.
 */
inline bool canAccessChannelPartner(const ChannelPartner& channelPartner)
{
    return !std::ranges::contains(channelPartner.ownRolesIds, kChannelPartnerReportsViewerId);
}

/**
 * Whether the user can log in to the organization, which has to be active for it.
 * @param ownRoleIds Roles of the user in the organization, including the role granted by the
 *     channel partner access level.
 * @param underChannelPartner Whether the organization belongs to a channel partner of the user.
 */
template<std::ranges::input_range Roles>
bool canLogInToOrganization(
    api::SaasState state, const Roles& ownRoleIds, bool underChannelPartner)
{
    if (state != api::SaasState::active)
        return false;

    // Without own roles the user has a part of the organization, e.g. a folder, and can log in.
    // Under a channel partner, no roles may mean a channel partner user without access.
    if (std::ranges::empty(ownRoleIds))
        return !underChannelPartner;

    // A System Health Viewer can't log in, unless the user has another role too.
    return std::ranges::any_of(
        ownRoleIds, [](const nx::Uuid& id) { return id != kOrganizationSystemHealthViewerId; });
}

/**
 * Whether the user with the given channel partners and organizations can log in to the
 * organization, the way the Welcome Screen allows it.
 */
NX_VMS_CLIENT_CORE_API bool canLogInToOrganization(nx::Uuid organizationId,
    const ChannelPartnerList& channelPartners,
    const OrganizationList& organizations);

} // namespace nx::vms::client::core
