// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "rhi_reference.h"

#include <mutex>
#include <unordered_map>

#include <QtGui/rhi/qrhi.h>

namespace nx::media {

namespace {

struct Registry
{
    std::mutex mutex;
    std::unordered_map<const QRhi*, std::shared_ptr<RhiReference>> references;
};

Registry& registry()
{
    static Registry instance;
    return instance;
}

} // namespace

RhiReference::RhiReference(QRhi* rhi): m_rhi(rhi)
{
}

RhiReference::~RhiReference()
{
}

std::shared_ptr<RhiReference> RhiReference::get(QRhi* rhi)
{
    if (!rhi)
        return {};

    auto& r = registry();
    std::shared_ptr<RhiReference> reference;
    {
        std::lock_guard lock(r.mutex);
        if (const auto it = r.references.find(rhi); it != r.references.end())
            return it->second;

        reference.reset(new RhiReference(rhi));
        r.references[rhi] = reference;
    }

    // Called by the QRhi destructor on the thread owning the QRhi, while the QRhi is still usable.
    rhi->addCleanupCallback(reference.get(),
        [reference](QRhi* rhi)
        {
            {
                auto& r = registry();
                std::lock_guard lock(r.mutex);
                if (const auto it = r.references.find(rhi);
                    it != r.references.end() && it->second == reference)
                {
                    r.references.erase(it);
                }
            }
            reference->invalidate();
        });

    return reference;
}

bool RhiReference::isValid() const
{
    return !m_invalidated;
}

bool RhiReference::refersTo(const QRhi* rhi) const
{
    std::shared_lock lock(m_mutex);
    return rhi && m_rhi == rhi;
}

bool RhiReference::access(const std::function<void(QRhi*)>& function) const
{
    if (m_invalidated)
        return false;

    std::shared_lock lock(m_mutex);
    if (!m_rhi)
        return false;

    function(m_rhi);
    return true;
}

void RhiReference::invalidate()
{
    // A reader-preferring lock (e.g. glibc rwlock) would not be taken while new access() calls
    // keep overlapping.
    m_invalidated = true;

    std::unique_lock lock(m_mutex); //< Waits for access() calls in progress.
    m_rhi = nullptr;
}

} // namespace nx::media
