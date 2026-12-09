// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <vector>

#include <gtest/gtest.h>

#include <nx/vms/client/core/access/organization_access.h>

namespace nx::vms::client::core {
namespace test {

namespace {

using SaasState = nx::vms::api::SaasState;

const nx::Uuid kOrganizationId("6c4b1a5e-0f43-4b8e-9a43-3f7d5e2b9a01");
const nx::Uuid kChannelPartnerId("8e6d3c7a-2b65-4d0a-9c65-5b9f7a4d1c23");

Organization organization(const std::vector<nx::Uuid>& roles, SaasState state = SaasState::active)
{
    return {
        .id = kOrganizationId,
        .name = "Organization",
        .effectiveState = state,
        .ownRolesIds = roles,
    };
}

ChannelPartner channelPartner()
{
    return {.id = kChannelPartnerId, .name = "Channel partner"};
}

bool canLogIn(const std::vector<Organization>& organizations,
    const std::vector<ChannelPartner>& channelPartners = {})
{
    return canLogInToOrganization(
        kOrganizationId, {.results = channelPartners}, {.results = organizations});
}

} // namespace

TEST(OrganizationAccessTest, userWithOrganizationRoleCanLogIn)
{
    EXPECT_TRUE(canLogIn({organization({kOrganizationLiveViewerId})}));
    EXPECT_TRUE(canLogIn({organization({kOrganizationAdministratorId})}));
}

TEST(OrganizationAccessTest, removedOrganizationIsNotAvailable)
{
    auto other = organization({kOrganizationAdministratorId});
    other.id = nx::Uuid::createUuid();

    EXPECT_FALSE(canLogIn({}));
    EXPECT_FALSE(canLogIn({other}));
}

TEST(OrganizationAccessTest, organizationIsFoundAmongOthers)
{
    auto other = organization({}, SaasState::suspended);
    other.id = nx::Uuid::createUuid();

    EXPECT_TRUE(canLogIn({other, organization({kOrganizationViewerId})}));
}

TEST(OrganizationAccessTest, notActiveOrganizationIsNotAvailable)
{
    const std::vector<nx::Uuid> roles{kOrganizationAdministratorId};

    EXPECT_FALSE(canLogIn({organization(roles, SaasState::suspended)}));
    EXPECT_FALSE(canLogIn({organization(roles, SaasState::shutdown)}));
}

TEST(OrganizationAccessTest, systemHealthViewerCanNotLogIn)
{
    EXPECT_FALSE(canLogIn({organization({kOrganizationSystemHealthViewerId})}));
    EXPECT_TRUE(
        canLogIn({organization({kOrganizationSystemHealthViewerId, kOrganizationViewerId})}));
}

TEST(OrganizationAccessTest, userWithAccessToOrganizationContentsCanLogIn)
{
    // E.g. a Cloud user with a shared Site of the Organization.
    EXPECT_TRUE(canLogIn({organization(/*roles*/ {})}));
}

TEST(OrganizationAccessTest, channelPartnerUserWithoutRolesCanNotLogIn)
{
    auto organizationOfPartner = organization(/*roles*/ {});
    organizationOfPartner.channelPartner = kChannelPartnerId;

    EXPECT_FALSE(canLogIn({organizationOfPartner}, {channelPartner()}));

    // The Channel Partner is not available to the User, so it is not a Channel Partner user.
    EXPECT_TRUE(canLogIn({organizationOfPartner}, /*channelPartners*/ {}));
}

TEST(OrganizationAccessTest, channelPartnerUserWithRoleCanLogIn)
{
    auto organizationOfPartner = organization({kOrganizationAdministratorId});
    organizationOfPartner.channelPartner = kChannelPartnerId;

    EXPECT_TRUE(canLogIn({organizationOfPartner}, {channelPartner()}));
}

TEST(OrganizationAccessTest, organizationOfUnavailableChannelPartnerIsNotAvailable)
{
    auto organizationOfPartner = organization({kOrganizationAdministratorId});
    organizationOfPartner.channelPartner = kChannelPartnerId;

    // The Welcome Screen does not show such a Channel Partner and its Organizations.
    auto reportsViewerPartner = channelPartner();
    reportsViewerPartner.ownRolesIds = {kChannelPartnerReportsViewerId};

    EXPECT_FALSE(canLogIn({organizationOfPartner}, {reportsViewerPartner}));
}

} // namespace test
} // namespace nx::vms::client::core
