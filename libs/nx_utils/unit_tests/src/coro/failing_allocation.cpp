// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "failing_allocation.h"

#include <cstdlib>
#include <new>

namespace nx::coro::test {

namespace {

// Allocations left before the one that fails; negative when none is to fail.
thread_local int t_allocationsBeforeFailure = -1;

void* allocate(std::size_t size)
{
    if (t_allocationsBeforeFailure == 0)
    {
        t_allocationsBeforeFailure = -1; //< Fails once.
        throw std::bad_alloc();
    }
    if (t_allocationsBeforeFailure > 0)
        --t_allocationsBeforeFailure;

    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

} // namespace

void failAllocation(int count)
{
    t_allocationsBeforeFailure = count;
}

void stopFailingAllocations()
{
    t_allocationsBeforeFailure = -1;
}

} // namespace nx::coro::test

// Every non-aligned form is replaced, so that memory never moves between these malloc-based ones
// and the versions of a sanitizer runtime, which would report an allocation-deallocation mismatch.
// The aligned forms stay the runtime's: they are used in matching pairs.

void* operator new(std::size_t size)
{
    return nx::coro::test::allocate(size);
}

void* operator new[](std::size_t size)
{
    return nx::coro::test::allocate(size);
}

void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept
{
    try
    {
        return nx::coro::test::allocate(size);
    }
    catch (...)
    {
        return nullptr;
    }
}

void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept
{
    return operator new(size, tag);
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t /*size*/) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, const std::nothrow_t& /*tag*/) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t /*size*/) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr, const std::nothrow_t& /*tag*/) noexcept
{
    std::free(ptr);
}
