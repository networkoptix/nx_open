// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>

#include <nx/vms/client/mobile/session/organization_access_watcher.h>

namespace nx::vms::client::mobile::test {

class TestOrganizationAccessWatcher;

/** Requests of the access to an Organization, which are answered by a test. */
class TestAccessRequests
{
public:
    /** Number of all requests, including the answered ones. */
    int count = 0;

    void add(TestOrganizationAccessWatcher* watcher)
    {
        ++count;
        m_watchers.push_back(watcher);
    }

    /** Answers the requests which are not answered yet. A destroyed watcher gets no answer. */
    void reply(std::optional<bool> canLogIn);

private:
    std::vector<QPointer<TestOrganizationAccessWatcher>> m_watchers;
};

/** The watcher which requests the access from a test instead of the Cloud. */
class TestOrganizationAccessWatcher: public OrganizationAccessWatcher
{
public:
    TestOrganizationAccessWatcher(nx::Uuid organizationId,
        TestAccessRequests* requests,
        std::chrono::milliseconds checkPeriod):
        OrganizationAccessWatcher(organizationId, checkPeriod),
        m_requests(requests)
    {
    }

    using OrganizationAccessWatcher::handleAccess;

protected:
    virtual void requestAccess() override { m_requests->add(this); }

private:
    TestAccessRequests* const m_requests;
};

inline void TestAccessRequests::reply(std::optional<bool> canLogIn)
{
    for (const auto& watcher: std::exchange(m_watchers, {}))
    {
        if (watcher)
            watcher->handleAccess(canLogIn);
    }
}

/** Processes events for the given time, at least once. */
inline void processEvents(std::chrono::milliseconds duration = {})
{
    QElapsedTimer timer;
    timer.start();
    do
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    } while (timer.elapsed() < duration.count());
}

/** Processes events until the condition is met or the timeout expires. */
inline bool waitFor(std::function<bool()> condition)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < 5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

    // Let possible extra signals arrive.
    QCoreApplication::processEvents();
    return condition();
}

} // namespace nx::vms::client::mobile::test
