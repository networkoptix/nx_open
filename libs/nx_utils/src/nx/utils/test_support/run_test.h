// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#if defined(USE_GMOCK)
    #include <gmock/gmock.h>
#endif

#include <QtCore/QCollator>
#include <QtCore/QCoreApplication>
#include <QtCore/QFileInfo>
#include <QtCore/QThread>

#include <nx/kit/ini_config.h>
#include <nx/utils/coro/unfinished_scopes.h>
#include <nx/utils/log/log_initializer.h>
#include <nx/utils/log/log_main.h>
#include <nx/utils/move_only_func.h>
#include <nx/utils/nx_utils_ini.h>
#include <nx/utils/rlimit.h>
#include <nx/utils/scope_guard.h>
#include <nx/utils/thread/sync_queue.h>

#include "test_options.h"

namespace nx {
namespace utils {
namespace test {

enum TestRunFlag
{
    /**
     * If set, each gtest assert failure will throw.
     * This is achieved be installing a custom gtest listener (by inheriting
     * testing::EmptyTestEventListener) and throwing on each failure from it.
     * NOTE: This is different from --gtest_throw_on_failure:
     * gtest_throw_on_failure exists to pass exceptions to third-party test frameworks.
     * So, it throws unhandled exception terminating the process as a result.
     * On the other hand, this flag exists to propagate fatal test failures from subroutines
     * to make such subroutines reusable in multiple tests.
     * The process termination is undesirable in this case.
     * See
     * https://github.com/google/googletest/blob/main/docs/advanced.md#propagating-fatal-failures
     * for more information.
     */
    throwOnFailure = 1,
};

class ThrowListener:
    public testing::EmptyTestEventListener
{
    virtual void OnTestPartResult(const testing::TestPartResult& result) override
    {
        using namespace ::testing;

        if (result.type() == TestPartResult::kFatalFailure &&
            !GTEST_FLAG(break_on_failure))  //< Throwing exception would cancel the interrupt signal.
        {
            throw AssertionException(result);
        }
    }
};

class TimeoutThread
{
public:
    TimeoutThread(std::chrono::seconds timeout)
    {
        NX_INFO(this, "Timeout %1 is set", timeout);
        m_thread = std::thread(
            [=, this]{ NX_CRITICAL(m_cancel.pop(timeout), "Timeout %1 has expired", timeout); });
    }

    ~TimeoutThread()
    {
        m_cancel.push();
        m_thread.join();
        NX_INFO(this, "Canceled");
    }

private:
    std::thread m_thread;
    utils::SyncQueue<void> m_cancel;
};

typedef std::vector<MoveOnlyFunc<void()>> DeinitFunctions;
typedef MoveOnlyFunc<DeinitFunctions(const ArgumentParser& args)> InitFunction;

/**
 * Fails a test that leaves more closed TaskScopes unfinished than it found: one of its tasks waits
 * on an operation that never completes. Tasks of closed scopes finish on their own threads, also
 * this one through its event queue, so it waits for them a while first.
 */
class UnfinishedTaskScopeListener: public testing::EmptyTestEventListener
{
public:
    static constexpr std::chrono::seconds kWaitLimit{10}; //< Only a hang reaches it.

    explicit UnfinishedTaskScopeListener(std::chrono::milliseconds waitLimit = kWaitLimit):
        m_waitLimit(waitLimit)
    {
    }

    virtual void OnTestStart(const testing::TestInfo& /*info*/) override
    {
        m_countAtStart = nx::coro::unfinishedTaskScopeCount();
    }

    virtual void OnTestEnd(const testing::TestInfo& info) override
    {
        if (const size_t count = waitForClosedScopes(); count > 0)
        {
            ADD_FAILURE() << info.test_suite_name() << "." << info.name() << " left " << count
                          << " closed task scopes with tasks that never finish";
        }
    }

    /** @return How many more closed scopes are unfinished than at OnTestStart(). */
    size_t waitForClosedScopes() const
    {
        using namespace std::chrono;
        const auto deadline = steady_clock::now() + m_waitLimit;
        while (nx::coro::unfinishedTaskScopeCount() > m_countAtStart
            && steady_clock::now() < deadline)
        {
            if (const auto app = QCoreApplication::instance();
                app && app->thread()->isCurrentThread())
                QCoreApplication::processEvents();
            std::this_thread::sleep_for(milliseconds(1));
        }

        const size_t count = nx::coro::unfinishedTaskScopeCount();
        return count > m_countAtStart ? count - m_countAtStart : 0;
    }

private:
    const std::chrono::milliseconds m_waitLimit;
    size_t m_countAtStart = 0;
};

/**
 * Sets up environment and runs Google Tests. Should be used for all unit tests.
 */
inline int runTest(
    int argc,
    const char* argv[],
    InitFunction extraInit = nullptr,
    int gtestRunFlags = 0)
{
    nx::TestOptions::setModuleName(QFileInfo(QString::fromLocal8Bit(argv[0])).baseName());

    nx::setOnAssertHandler([&](const QString& m) { FAIL() << m.toStdString(); });
    nx::enableQtMessageAsserts();
    nx::kit::IniConfig::setOutput(nullptr);

    std::vector<const char*> extendedArgs;
    for (int i = 0; i < argc; ++i)
        extendedArgs.push_back(argv[i]);

    /* Disable log rotation for unit tests. */
    if (std::find_if(extendedArgs.begin(), extendedArgs.end(),
        [](const auto& elem) { return QString(elem).startsWith("--log"); }) != extendedArgs.end())
    {
        extendedArgs.insert(extendedArgs.end(),
            {"--log/maxLogVolumeSizeB=10737418240", "--log/maxLogFileSizeB=10737418240"});
    }

    if (gtestRunFlags & TestRunFlag::throwOnFailure)
        testing::UnitTest::GetInstance()->listeners().Append(new ThrowListener);
    testing::UnitTest::GetInstance()->listeners().Append(new UnfinishedTaskScopeListener);
    argc = (int)extendedArgs.size();
    extendedArgs.push_back(nullptr);

    // NOTE: On osx InitGoogleTest(...) should be called independent of InitGoogleMock(...).
    ::testing::InitGoogleTest(&argc, (char**) extendedArgs.data());
    ::testing::FLAGS_gtest_death_test_style = "threadsafe";

    #if defined(USE_GMOCK)
        ::testing::InitGoogleMock(&argc, (char**) extendedArgs.data());
    #endif

    ArgumentParser args(argc, extendedArgs.data());

    TestOptions::setLoadFactor(nx::utils::Ini().loadFactor);
    TestOptions::applyArguments(args);

    nx::log::initializeGlobally(args);
    nx::log::lockConfiguration();

    std::unique_ptr<TimeoutThread> timeoutThread;
    if (const auto timeout = args.get<size_t>("timeout", "timeoutS"))
        timeoutThread = std::make_unique<TimeoutThread>(std::chrono::seconds(*timeout));

    DeinitFunctions deinitFunctions;
    if (extraInit)
        deinitFunctions = extraInit(args);

    nx::utils::rlimit::setMaxFileDescriptors();

    // In macOS QCollator initialization is not thread-safe, so we need to initialize it before the
    // tests may try to initialize it simultaneously from different threads.
    QCollator collator;

    const int result = RUN_ALL_TESTS();
    for (const auto& deinit: deinitFunctions)
        deinit();

    return result;
}

inline int runTest(
    int argc,
    char* argv[],
    InitFunction extraInit = nullptr,
    int gtestRunFlags = 0)
{
    return runTest(
        argc,
        (const char**) argv,
        std::move(extraInit),
        gtestRunFlags);
}

} // namespace test
} // namespace utils
} // namespace nx
