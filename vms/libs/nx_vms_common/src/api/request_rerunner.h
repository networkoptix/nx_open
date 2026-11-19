// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include <nx/network/http/auth_tools.h>
#include <nx/utils/coro/task.h>
#include <nx/utils/move_only_func.h>
#include <nx/utils/scope_guard.h>
#include <nx/vms/utils/abstract_session_token_helper.h>

namespace nx::vms::common {

// A helper class to rerun requests that require a fresh authorization token.
// For security reasons, some privileged API requests can be executed only with a recently
// issued authorization token. If the token is not fresh enough, such request will fail,
// returning an error, and the user should be asked to enter his password and authorize again.
// After that the request is resend with a new authorization token. Since the Client can send
// several privileged request simultaneously, they all could fail at once. Only one
// authorization dialog should be shown in that case. Also it's possible that responses for
// some failed requests will be delivered after this dialog has been closed (e.g. because of a
// slow internet connection), and another dialog should not be shown in that case.
// The user may also dismiss the authorization dialog instead of entering the password. Whether
// the token refresh failed because of such cancellation or because of an actual error is
// reported via RefreshError (userCancelled vs internalError).
class NX_VMS_COMMON_API RequestRerunner
{
public:
    using RefreshError = AbstractSessionTokenHelper::RefreshError;
    using RefreshResult = AbstractSessionTokenHelper::RefreshResult;

    nx::coro::Task<RefreshResult> getNewToken(
        nx::vms::common::SessionTokenHelperPtr helper);

    /** Skips the token refresh still queued, also while this object is kept alive. Any thread. */
    void close() { m_waitingRequests->closed = true; }

private:
    using ResendRequestFunc = nx::MoveOnlyFunc<void(RefreshResult)>;

    // Filled and rerun on the application thread.
    struct WaitingRequests
    {
        std::vector<ResendRequestFunc> requests;
        std::atomic<bool> closed = false;

        void rerun(const RefreshResult& result)
        {
            decltype(requests) awaitingRequests;
            std::swap(awaitingRequests, requests);

            for (auto& request: awaitingRequests)
            {
                if (auto callback = std::move(request))
                    callback(result);
            }
        }
    };

    auto receiveToken()
    {
        return nx::coro::makeCallbackSender<RefreshResult>(
            [this](const auto& completer)
            {
                m_waitingRequests->requests.push_back(
                    [completer](RefreshResult result) { completer(std::move(result)); });
            });
    }

    bool hasRequestsToRerun() const { return !m_waitingRequests->requests.empty(); }

private:
    // Shared with the token refresh queued by getNewToken(), which may outlive this object.
    const std::shared_ptr<WaitingRequests> m_waitingRequests = std::make_shared<WaitingRequests>();
};

} // namespace nx::vms::common
