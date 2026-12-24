// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "webrtc_reader.h"

#include <nx/utils/log/log.h>

namespace nx::webrtc {

using namespace std::chrono;

Reader::Reader(size_t maxSize): m_maxSize(maxSize)
{
    NX_ASSERT(m_maxSize != 0);
}

Reader::~Reader()
{
    NX_ASSERT(!isStarted());
}

void Reader::open()
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    m_opened = true;
    startOverUnsafe();
}

void Reader::close()
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    m_opened = false;
    m_queue.clear();
    m_wait.wakeAll();
}

bool Reader::isOpened() const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    return m_opened;
}

QnAbstractMediaDataPtr Reader::next(milliseconds timeout)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    const auto deadline = steady_clock::now() + timeout;
    while (m_queue.empty())
    {
        if (!m_opened || !m_receiver)
            return nullptr;

        const auto left = duration_cast<milliseconds>(deadline - steady_clock::now());
        if (left <= milliseconds::zero())
            return nullptr;

        m_wait.wait(&m_mutex, left);
    }

    auto media = std::move(m_queue.front());
    m_queue.pop_front();
    return media;
}

bool Reader::pushFrame(QnAbstractMediaDataPtr media)
{
    if (!media)
        return true;

    NX_MUTEX_LOCKER lock(&m_mutex);
    if (!m_opened)
        return true; //< Nobody reads it.

    if (m_queue.size() >= m_maxSize)
    {
        NX_DEBUG(this, "The reading has fallen %1 frames behind, start over", m_queue.size());
        startOverUnsafe();
    }

    if (m_waitingForKeyframe)
    {
        if (!media->isKeyFrame())
            return false;
        m_waitingForKeyframe = false;
    }

    m_queue.push_back(std::move(media));
    m_wait.wakeAll();
    return true;
}

void Reader::attach(const Receiver* receiver)
{
    NX_ASSERT(receiver);
    NX_MUTEX_LOCKER lock(&m_mutex);
    m_receiver = receiver;
    // The frames of another publish are not to follow those of the previous one.
    startOverUnsafe();
}

void Reader::detach(const Receiver* receiver)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    if (m_receiver != receiver)
        return;

    m_receiver = nullptr;
    m_wait.wakeAll();
}

bool Reader::isStarted() const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    return m_receiver;
}

AudioLayoutConstPtr Reader::audioLayout() const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    return m_audioLayout;
}

void Reader::setAudioLayout(AudioLayoutConstPtr layout)
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    m_audioLayout = layout;
}

void Reader::startOverUnsafe()
{
    m_queue.clear();
    m_waitingForKeyframe = true;
}

} // namespace nx::webrtc
