// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <cstddef>

namespace nx::coro {

/**
 * Closed TaskScopes whose tasks have not finished yet, process-wide. A cancelled task finishes
 * once its awaited operation completes, so the count returns to 0 shortly after its scopes are
 * closed. A scope stays counted if a task waits on an operation that never completes, e.g. one
 * whose onStop neither completes it nor makes its API call back. Logged at process exit if not 0,
 * and checked after each test by nx::utils::test::runTest().
 */
NX_UTILS_API size_t unfinishedTaskScopeCount();

namespace detail {

NX_UTILS_API void taskScopeClosed();
NX_UTILS_API void closedTaskScopeFinished();

} // namespace detail

} // namespace nx::coro
