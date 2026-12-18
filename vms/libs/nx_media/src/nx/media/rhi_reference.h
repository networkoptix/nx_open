// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <shared_mutex>

class QRhi;

namespace nx::media {

/**
 * Reference to a QRhi which can be used on any thread, although the QRhi belongs to another thread
 * which may destroy it at any moment.
 *
 * Qt destroys the QRhi of a window and creates a new one when the graphics device is lost
 * (QPlatformBackingStore::graphicsDeviceReportedLost()), and the new QRhi may get the address of
 * the old one, so a raw QRhi pointer can neither be dereferenced nor compared after that. The
 * reference is invalidated by the QRhi cleanup callback before the QRhi is destroyed, and the
 * destruction waits until the functions running with access() return.
 */
class NX_MEDIA_API RhiReference
{
public:
    /**
     * Returns the reference to the QRhi (null for null), the same one until the QRhi is destroyed,
     * and a new one for a new QRhi, even if it has the address of the destroyed one. Must be
     * called on the thread owning the QRhi.
     */
    static std::shared_ptr<RhiReference> get(QRhi* rhi);

    ~RhiReference();

    /**
     * Whether the QRhi is neither destroyed nor being destroyed. It can be destroyed right after
     * the call.
     */
    bool isValid() const;

    /** Whether this is the reference to the given existing QRhi. */
    bool refersTo(const QRhi* rhi) const;

    /**
     * Calls the function with the QRhi, which is not destroyed until the function returns.
     * Returns false without calling the function if the QRhi is destroyed or being destroyed.
     * The thread owning the QRhi waits for the functions in progress before destroying the QRhi,
     * so a function must not wait for that thread, and its duration (e.g. decoding of a frame)
     * delays the destruction.
     */
    bool access(const std::function<void(QRhi*)>& function) const;

private:
    explicit RhiReference(QRhi* rhi);
    void invalidate();

private:
    mutable std::shared_mutex m_mutex;
    QRhi* m_rhi = nullptr;
    std::atomic<bool> m_invalidated = false; //< Set before waiting for access() calls.
};

} // namespace nx::media
