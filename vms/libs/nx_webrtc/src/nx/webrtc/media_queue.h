// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <deque>
#include <map>
#include <vector>

#include <nx/media/media_data_packet.h>
#include <nx/utils/thread/mutex.h>

namespace nx::vms::server {

/**
 * Packets queued per key, which is the stream a packet belongs to. Packets are shared between
 * the consumers of a Device, so the key goes beside a packet rather than into it. A queue of one
 * stream may go without one.
 */
class NX_WEBRTC_API MediaQueue
{
public:
    struct Entry
    {
        nx::Uuid key;
        QnConstAbstractMediaDataPtr media;
    };

    MediaQueue(int maxSize);
    void putData(const QnConstAbstractMediaDataPtr& data, nx::Uuid key = {});
    QnConstAbstractMediaDataPtr popData(bool blocked = false);
    // Like popData(), with the key the packet was put under; an empty Entry if there is none.
    Entry popEntry(bool blocked = false);
    void stop();
    void setMaxSize(int maxSize);
    void clearUnprocessedData();
    // Drops data queued under `key` and makes its video wait for a keyframe again.
    void clearDataFor(nx::Uuid key);

    int size() const;

private:
    std::chrono::microseconds getDurationUnsafe();
    void clearTillLastGopUnsafe();

private:
    int m_maxSize;
    std::deque<Entry> m_mediaQueue;
    // Per key, per channel: the queue skips video until the first keyframe of that channel.
    std::map<nx::Uuid, std::vector<bool>> m_keyDataFound;

    nx::WaitCondition m_waitForFrame;
    mutable nx::Mutex m_mutex;
    std::atomic<bool> m_needToStop = false;
};

} // namespace nx::vms::server
