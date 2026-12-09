// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organization_access.h"

namespace nx::vms::client::core {

bool canLogInToOrganization(nx::Uuid organizationId,
    const ChannelPartnerList& channelPartners,
    const OrganizationList& organizations)
{
    const auto& organizationList = organizations.results;
    const auto organizationIt =
        std::ranges::find(organizationList, organizationId, &Organization::id);
    if (organizationIt == organizationList.end())
        return false;

    // An organization of a channel partner of the user is shown under it, and only if the
    // channel partner is available.
    const auto& channelPartnerList = channelPartners.results;
    const auto channelPartnerIt = organizationIt->channelPartner.isNull()
        ? channelPartnerList.end()
        : std::ranges::find(
              channelPartnerList, organizationIt->channelPartner, &ChannelPartner::id);
    const bool underChannelPartner = channelPartnerIt != channelPartnerList.end();
    if (underChannelPartner && !canAccessChannelPartner(*channelPartnerIt))
        return false;

    return canLogInToOrganization(
        organizationIt->effectiveState, organizationIt->ownRolesIds, underChannelPartner);
}

} // namespace nx::vms::client::core
