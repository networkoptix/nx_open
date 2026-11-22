// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/vms/client/core/network/cloud_user_profile_watcher.h>

namespace nx::vms::client::core {
namespace test {

TEST(CloudUserProfileWatcher, fullNameWithoutStatusWatcherIsEmpty)
{
    const CloudUserProfileWatcher watcher; //< QML sets statusWatcher later, or never.

    EXPECT_TRUE(watcher.fullName().isEmpty());
    EXPECT_TRUE(watcher.avatarUrl().isEmpty());
}

} // namespace test
} // namespace nx::vms::client::core
