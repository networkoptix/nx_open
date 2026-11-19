// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

namespace nx::coro::test {

/**
 * Makes the `count`-th non-aligned operator new on the calling thread from now, counting from 0,
 * fail: it throws std::bad_alloc, or returns null for the nothrow forms. Other threads are not
 * affected.
 */
void failAllocation(int count);

/** Undoes failAllocation() if that allocation has not happened yet. */
void stopFailingAllocations();

} // namespace nx::coro::test
