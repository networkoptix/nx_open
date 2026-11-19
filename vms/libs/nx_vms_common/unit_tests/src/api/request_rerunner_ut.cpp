// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <functional>
#include <memory>

#include <gtest/gtest.h>

#include <QtCore/QCoreApplication>

#include <api/request_rerunner.h>

namespace nx::vms::common::test {

namespace {

class FakeSessionTokenHelper: public AbstractSessionTokenHelper
{
public:
    virtual RefreshResult refreshSession() override
    {
        ++refreshCount;
        if (onRefresh)
            onRefresh();
        return std::unexpected(RefreshError::userCancelled);
    }

    virtual QString password() const override { return {}; }

    int refreshCount = 0;
    std::function<void()> onRefresh; //< E.g. what a nested event loop of a dialog does.
};

} // namespace

TEST(RequestRerunner, refresh_queued_by_a_destroyed_rerunner_is_skipped)
{
    auto helper = std::make_shared<FakeSessionTokenHelper>();
    {
        RequestRerunner rerunner;
        nx::coro::TaskScope scope;
        scope.spawn(rerunner.getNewToken(helper), [](auto) noexcept {});
        scope.close(); //< As ~ServerConnection does, before the queued refresh runs.
    }

    QCoreApplication::processEvents();

    EXPECT_EQ(0, helper->refreshCount);
}

TEST(RequestRerunner, refresh_queued_by_a_closed_rerunner_is_skipped)
{
    auto helper = std::make_shared<FakeSessionTokenHelper>();
    RequestRerunner rerunner; //< Kept alive, as by a task of its connection still finishing.
    nx::coro::TaskScope scope;
    scope.spawn(rerunner.getNewToken(helper), [](auto) noexcept {});
    rerunner.close();
    scope.close();

    QCoreApplication::processEvents();

    EXPECT_EQ(0, helper->refreshCount);
}

TEST(RequestRerunner, rerunner_destroyed_during_refresh_is_not_used)
{
    auto helper = std::make_shared<FakeSessionTokenHelper>();
    auto rerunner = std::make_unique<RequestRerunner>();
    auto scope = std::make_unique<nx::coro::TaskScope>();
    scope->spawn(rerunner->getNewToken(helper), [](auto) noexcept {});

    helper->onRefresh = [&]()
    {
        scope.reset();
        rerunner.reset();
    };
    QCoreApplication::processEvents();

    EXPECT_EQ(1, helper->refreshCount);
    EXPECT_EQ(nullptr, rerunner);
}

} // namespace nx::vms::common::test
