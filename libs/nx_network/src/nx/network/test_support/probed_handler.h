// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <memory>
#include <utility>

namespace nx::network::test {

struct HandlerProbe
{
    std::atomic<int> calls = 0;
    std::atomic<int> destroyedUncalled = 0;
};

/** A completion handler counting its calls, and its destruction if it was not called. */
template<typename... Args>
class ProbedHandler
{
public:
    explicit ProbedHandler(std::shared_ptr<HandlerProbe> probe): m_probe(std::move(probe)) {}

    ProbedHandler(ProbedHandler&& other) noexcept:
        m_probe(std::move(other.m_probe)),
        m_called(other.m_called)
    {
    }

    ~ProbedHandler()
    {
        if (m_probe && !m_called)
            ++m_probe->destroyedUncalled;
    }

    void operator()(Args...)
    {
        m_called = true;
        ++m_probe->calls;
    }

private:
    std::shared_ptr<HandlerProbe> m_probe;
    bool m_called = false;
};

} // namespace nx::network::test
