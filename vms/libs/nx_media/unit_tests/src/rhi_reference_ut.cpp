// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <QtGui/rhi/qrhi.h>

#include <nx/media/ffmpeg/hw_video_api.h>
#include <nx/media/rhi_reference.h>

namespace nx::media::test {

using namespace std::chrono_literals;

namespace {

static constexpr auto kTimeout = 10s;

std::unique_ptr<QRhi> createNullRhi()
{
    QRhiNullInitParams params;
    return std::unique_ptr<QRhi>(QRhi::create(QRhi::Null, &params));
}

} // namespace

TEST(RhiReference, noReferenceForNullRhi)
{
    EXPECT_FALSE(RhiReference::get(nullptr));
}

TEST(RhiReference, sameReferenceForSameRhi)
{
    const auto rhi = createNullRhi();
    ASSERT_TRUE(rhi);

    const auto reference = RhiReference::get(rhi.get());
    ASSERT_TRUE(reference);
    EXPECT_EQ(reference, RhiReference::get(rhi.get()));
    EXPECT_TRUE(reference->isValid());
    EXPECT_TRUE(reference->refersTo(rhi.get()));
    EXPECT_FALSE(reference->refersTo(nullptr));

    QRhi* accessedRhi = nullptr;
    EXPECT_TRUE(reference->access([&](QRhi* rhi) { accessedRhi = rhi; }));
    EXPECT_EQ(rhi.get(), accessedRhi);
}

TEST(RhiReference, invalidAfterRhiDestruction)
{
    auto rhi = createNullRhi();
    ASSERT_TRUE(rhi);
    const auto reference = RhiReference::get(rhi.get());
    ASSERT_TRUE(reference);

    rhi.reset();

    EXPECT_FALSE(reference->isValid());

    bool isCalled = false;
    EXPECT_FALSE(reference->access([&](QRhi* /*rhi*/) { isCalled = true; }));
    EXPECT_FALSE(isCalled);
}

TEST(RhiReference, newReferenceForNewRhi)
{
    auto rhi = createNullRhi();
    ASSERT_TRUE(rhi);
    const auto oldReference = RhiReference::get(rhi.get());
    ASSERT_TRUE(oldReference);

    rhi.reset();

    // The new QRhi may get the address of the destroyed one.
    rhi = createNullRhi();
    ASSERT_TRUE(rhi);
    const auto newReference = RhiReference::get(rhi.get());
    ASSERT_TRUE(newReference);

    EXPECT_NE(oldReference, newReference);
    EXPECT_FALSE(oldReference->isValid());
    EXPECT_FALSE(oldReference->refersTo(rhi.get()));
    EXPECT_TRUE(newReference->isValid());
    EXPECT_TRUE(newReference->refersTo(rhi.get()));
}

TEST(RhiReference, newReferenceForNewRhiAtAddressOfDestroyedOne)
{
    std::unique_ptr<QRhi> rhi;
    std::shared_ptr<RhiReference> oldReference;
    for (int i = 0; i < 100 && !rhi; ++i)
    {
        auto oldRhi = createNullRhi();
        ASSERT_TRUE(oldRhi);
        oldReference = RhiReference::get(oldRhi.get());
        const auto oldAddress = reinterpret_cast<std::uintptr_t>(oldRhi.get());
        oldRhi.reset();

        auto newRhi = createNullRhi();
        ASSERT_TRUE(newRhi);
        if (reinterpret_cast<std::uintptr_t>(newRhi.get()) == oldAddress)
            rhi = std::move(newRhi);
    }

    if (!rhi)
        GTEST_SKIP() << "No new QRhi got the address of a destroyed one";

    const auto newReference = RhiReference::get(rhi.get());
    ASSERT_TRUE(newReference);
    EXPECT_NE(oldReference, newReference);
    EXPECT_FALSE(oldReference->refersTo(rhi.get()));
    EXPECT_TRUE(newReference->isValid());
    EXPECT_TRUE(newReference->refersTo(rhi.get()));
}

TEST(IsSameRhi, comparesAddresses)
{
    const auto rhi = createNullRhi();
    const auto otherRhi = createNullRhi();
    ASSERT_TRUE(rhi);
    ASSERT_TRUE(otherRhi);
    const auto reference = RhiReference::get(rhi.get());

    EXPECT_TRUE(isSameRhi(*rhi, rhi.get(), reference));
    EXPECT_TRUE(isSameRhi(*rhi, rhi.get(), /*decoderRhiReference*/ nullptr));
    EXPECT_FALSE(isSameRhi(*otherRhi, rhi.get(), reference));
    EXPECT_FALSE(isSameRhi(*otherRhi, rhi.get(), /*decoderRhiReference*/ nullptr));
}

TEST(IsSameRhi, newRhiAtAddressOfDestroyedOneIsNotSame)
{
    auto destroyedRhi = createNullRhi();
    ASSERT_TRUE(destroyedRhi);
    const auto destroyedRhiReference = RhiReference::get(destroyedRhi.get());
    destroyedRhi.reset();

    const auto rhi = createNullRhi();
    ASSERT_TRUE(rhi);

    // The decoder keeps the address of its QRhi, which is the same as the one of the new QRhi.
    EXPECT_FALSE(isSameRhi(*rhi, /*decoderRhi*/ rhi.get(), destroyedRhiReference));
}

TEST(RhiReference, destructionWaitsForAccess)
{
    auto rhi = createNullRhi();
    ASSERT_TRUE(rhi);
    const auto reference = RhiReference::get(rhi.get());
    ASSERT_TRUE(reference);

    std::promise<void> accessStarted;
    std::atomic<bool> accessFinished = false;
    std::thread thread(
        [&]()
        {
            reference->access(
                [&](QRhi* rhi)
                {
                    accessStarted.set_value();
                    std::this_thread::sleep_for(100ms);

                    // The QRhi is still usable.
                    EXPECT_EQ(QRhi::Null, rhi->backend());
                    accessFinished = true;
                });
        });

    const bool isAccessStarted =
        accessStarted.get_future().wait_for(kTimeout) == std::future_status::ready;
    rhi.reset();
    EXPECT_TRUE(isAccessStarted);
    EXPECT_TRUE(accessFinished);
    EXPECT_FALSE(reference->isValid());

    thread.join();
}

TEST(RhiReference, accessCallsDoNotBlockEachOther)
{
    const auto rhi = createNullRhi();
    ASSERT_TRUE(rhi);
    const auto reference = RhiReference::get(rhi.get());
    ASSERT_TRUE(reference);

    const auto deadline = std::chrono::steady_clock::now() + kTimeout;
    std::atomic<int> callsInProgress = 0;
    const auto waitForOtherCall = [&](bool* isOtherCallInProgress)
    {
        reference->access(
            [&](QRhi* /*rhi*/)
            {
                ++callsInProgress;
                while (callsInProgress < 2 && std::chrono::steady_clock::now() < deadline)
                    std::this_thread::yield();
                *isOtherCallInProgress = callsInProgress == 2;
            });
    };

    bool isOtherCallInProgressInThread = false;
    std::thread thread(waitForOtherCall, &isOtherCallInProgressInThread);
    bool isOtherCallInProgress = false;
    waitForOtherCall(&isOtherCallInProgress);
    thread.join();

    EXPECT_TRUE(isOtherCallInProgress);
    EXPECT_TRUE(isOtherCallInProgressInThread);
}

TEST(RhiReference, newAccessDoesNotDelayDestruction)
{
    using Clock = std::chrono::steady_clock;
    static constexpr int kMinAccessCount = 100;

    auto rhi = createNullRhi();
    ASSERT_TRUE(rhi);
    const auto reference = RhiReference::get(rhi.get());
    ASSERT_TRUE(reference);

    // Overlapping access() calls would hold off a reader-preferring lock until the timeout.
    const auto deadline = Clock::now() + kTimeout;
    std::atomic<int> accessCount = 0;
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
    {
        threads.emplace_back(
            [&]()
            {
                const auto accessFunction = [&](QRhi* /*rhi*/)
                {
                    ++accessCount;
                    std::this_thread::sleep_for(1ms);
                };

                while (Clock::now() < deadline && reference->access(accessFunction))
                {
                }
            });
    }

    while (accessCount < kMinAccessCount && Clock::now() < deadline)
        std::this_thread::yield();

    const auto destructionStart = Clock::now();
    rhi.reset();
    const auto destructionTime = Clock::now() - destructionStart;

    for (auto& thread: threads)
        thread.join();

    EXPECT_GE(accessCount, kMinAccessCount);
    EXPECT_LT(destructionTime, kTimeout / 2);
    EXPECT_FALSE(reference->isValid());
}

} // namespace nx::media::test
