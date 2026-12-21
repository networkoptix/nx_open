// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "media_queue.h"

#include <nx/media/video_data_packet.h>
#include <nx/utils/log/log.h>

namespace nx::vms::server {

MediaQueue::MediaQueue(int maxSize):
    m_maxSize(maxSize)
{
}

// Normally should drop only first gop for the first appeared channel in media queue, and all audio
// before. If there is no keyframes in queue clear queue().
void MediaQueue::clearTillLastGopUnsafe()
{
    NX_DEBUG(this, "Clear media queue due to overflow, size: %1", m_mediaQueue.size());

    for (auto media = m_mediaQueue.begin(); media != m_mediaQueue.end(); ++media)
    {
        bool isKeyFrame = false;
        if (const auto* video = dynamic_cast<const QnCompressedVideoData*>(media->media.get()))
            isKeyFrame = video->isKeyFrame();

        if (isKeyFrame)
        {
            auto key = media->key;
            auto channelNumber = media->media->channelNumber;
            NX_DEBUG(this, "Clear GOP for stream: %1, channel: %2", key, channelNumber);
            media->media->flags |= QnAbstractMediaData::MediaFlags_Discontinuity;
            bool removed = false;
            auto erasedVideoStart = std::remove_if(m_mediaQueue.begin(),
                media,
                [&channelNumber, key, &removed](const Entry& value)
                {
                    if (const auto* video =
                            dynamic_cast<const QnCompressedVideoData*>(value.media.get()))
                    {
                        if (video->channelNumber == channelNumber && value.key == key)
                        {
                            removed = true;
                            return true;
                        }
                    }
                    return false;
                });
            if (removed)
            {
                // Clean not video packets until the same key frame,
                media = m_mediaQueue.erase(erasedVideoStart, media);
                auto erasedAudioStart = std::remove_if(m_mediaQueue.begin(),
                    media,
                    [key](const Entry& value)
                    {
                        return value.key == key
                            && value.media->dataType != QnAbstractMediaData::VIDEO;
                    });
                m_mediaQueue.erase(erasedAudioStart, media);
                // `media` is invalidated at this moment.
                NX_DEBUG(this, "Media queue size after clean: %1", m_mediaQueue.size());
                return;
            }
        }
    }
    // Fallback.
    m_mediaQueue.clear();
    m_keyDataFound.clear();
}

void MediaQueue::setMaxSize(int maxSize)
{
    m_maxSize = maxSize;
}

int MediaQueue::size() const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    return (int) m_mediaQueue.size();
}

void MediaQueue::putData(const QnConstAbstractMediaDataPtr& media, nx::Uuid key)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    if ((int)m_mediaQueue.size() >= m_maxSize)
        clearTillLastGopUnsafe();

    if (const auto& video = std::dynamic_pointer_cast<const QnCompressedVideoData>(media))
    {
        const bool isKeyFrame = video->isKeyFrame();
        auto& keyDataFound = m_keyDataFound[key];
        if (keyDataFound.size() <= video->channelNumber)
            keyDataFound.resize(video->channelNumber + 1);
        if (isKeyFrame)
            keyDataFound[video->channelNumber] = true;
        if (!keyDataFound[video->channelNumber] && !isKeyFrame)
        {
            NX_VERBOSE(this, "Skip data, waiting for keyframe: %1", media);
            return;
        }
    }
    m_mediaQueue.push_back({key, media});
    m_needToStop = false;
    m_waitForFrame.wakeAll();
}

QnConstAbstractMediaDataPtr MediaQueue::popData(bool blocked)
{
    return popEntry(blocked).media;
}

MediaQueue::Entry MediaQueue::popEntry(bool blocked)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    if (blocked)
    {
        while (m_mediaQueue.empty() && !m_needToStop)
            m_waitForFrame.wait(&m_mutex);
    }

    if (m_mediaQueue.empty())
        return {};

    auto entry = std::move(m_mediaQueue.front());
    m_mediaQueue.pop_front();
    return entry;
}

void MediaQueue::stop()
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    m_needToStop = true;
    m_waitForFrame.wakeAll();
}

void MediaQueue::clearUnprocessedData()
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    m_mediaQueue.clear();
    m_keyDataFound.clear();
}

void MediaQueue::clearDataFor(nx::Uuid key)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    std::erase_if(m_mediaQueue, [key](const Entry& value) { return value.key == key; });
    // The stream restarts from scratch, so require a keyframe again, like clearUnprocessedData().
    m_keyDataFound.erase(key);
}

} // namespace nx::vms::server
