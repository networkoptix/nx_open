// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/skin/resource_icon_cache.h>

namespace nx::vms::client::core::test {

/** The resource tree of an Organization shows cameras of the Sites which are not connected. */
TEST(ResourceIconCacheTest, camerasOfNotConnectedSiteHaveIcons)
{
    ApplicationContext appContext{
        ApplicationContext::Mode::unitTests, Qn::SerializationFormat::json};

    using Cache = ResourceIconCache;
    Cache cache;

    const auto hasIcon = [&cache](Cache::Key key)
    {
        return !cache
                    .iconPixmap(key,
                        /*requestedSize*/ {20, 20},
                        /*svgColorSubstitutions*/ {})
                    .isNull();
    };

    // The Site is offline.
    EXPECT_TRUE(hasIcon(Cache::Camera | Cache::Offline));
    EXPECT_TRUE(hasIcon(Cache::VirtualCamera | Cache::Offline));

    // The Site requires authorization.
    EXPECT_TRUE(hasIcon(Cache::Camera | Cache::Unauthorized));
    EXPECT_TRUE(hasIcon(Cache::VirtualCamera | Cache::Unauthorized));

    // The Site is being connected, e.g. after the authorization is requested.
    EXPECT_TRUE(hasIcon(Cache::CrossSystemStatus | Cache::Control));
}

} // namespace nx::vms::client::core::test
