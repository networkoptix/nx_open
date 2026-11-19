// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "request_rerunner.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QThread>

#include <nx/utils/log/assert.h>

namespace nx::vms::common {

nx::coro::Task<RequestRerunner::RefreshResult> RequestRerunner::getNewToken(
    nx::vms::common::SessionTokenHelperPtr helper)
{
    NX_ASSERT(QThread::currentThread() == qApp->thread());

    if (!hasRequestsToRerun())
    {
        // The rerunner may be closed or destroyed, on any thread, before the call runs, or
        // destroyed while refreshSession() runs a nested event loop (e.g. a password dialog): the
        // call holds the waiting requests, not the rerunner.
        QMetaObject::invokeMethod(
            qApp,
            [weakRequests = std::weak_ptr<WaitingRequests>(m_waitingRequests), helper]()
            {
                const auto waitingRequests = weakRequests.lock();
                if (!waitingRequests || waitingRequests->closed)
                    return;

                waitingRequests->rerun(helper->refreshSession());
            },
            Qt::QueuedConnection);
    }

    auto newToken = co_await receiveToken();

    co_return newToken;
}

} // namespace nx::vms::common
