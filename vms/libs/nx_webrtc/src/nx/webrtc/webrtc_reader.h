// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>
#include <deque>

#include <core/resource/resource_media_layout_fwd.h>
#include <nx/media/media_data_packet.h>
#include <nx/utils/thread/mutex.h>

namespace nx::webrtc {

class Receiver;

/**
 * Hands the frames a publisher sends over to the live data provider of its Device, which is the
 * only one to read them: what the viewers need, the last GOP included, is kept further on by the
 * camera. The reading starts with a keyframe once the stream is opened, and starts over with the
 * next one if the reading falls `maxSize` frames behind. Thread-safe.
 */
class NX_WEBRTC_API Reader
{
public:
    static constexpr size_t kMaxSize = 100;

    explicit Reader(size_t maxSize = kMaxSize);
    ~Reader();

    // For the live data provider.
    void open();
    void close(); //< Also wakes next() up.
    bool isOpened() const;
    /** @return Null if no frame comes in `timeout`, or if closed, or with no publisher. */
    QnAbstractMediaDataPtr next(std::chrono::milliseconds timeout);

    // For the Receiver.
    /**
     * @return False if the frame is dropped as a keyframe is awaited, which the publisher is to be
     *     asked for.
     */
    bool pushFrame(QnAbstractMediaDataPtr media);
    /**
     * Makes `receiver` the source of the frames. The Reader belongs to the Device, so the Receiver
     * of its next publish may be attached while that of the previous one still is.
     */
    void attach(const Receiver* receiver);
    /** Detaches `receiver`, unless another Receiver has been attached since. */
    void detach(const Receiver* receiver);
    bool isStarted() const; //< Whether a Receiver is attached.

    AudioLayoutConstPtr audioLayout() const;
    void setAudioLayout(AudioLayoutConstPtr layout);

private:
    void startOverUnsafe();

private:
    const size_t m_maxSize;
    mutable nx::Mutex m_mutex;
    nx::WaitCondition m_wait;
    std::deque<QnAbstractMediaDataPtr> m_queue;
    bool m_opened = false;
    bool m_waitingForKeyframe = true;
    const Receiver* m_receiver = nullptr;
    AudioLayoutConstPtr m_audioLayout;
};

} // namespace nx::webrtc
