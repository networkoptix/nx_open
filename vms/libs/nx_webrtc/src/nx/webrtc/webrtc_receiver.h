// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/utils/elapsed_timer.h>

#include "webrtc_ice.h"
#include "webrtc_reader.h"

namespace nx::webrtc {

/**
 * Feeds the Reader of a Device with what its publisher sends. It is started by the Ice that has
 * locked the Session, once the streaming is up, and stopped by it as it stops, or by ~Session()
 * if the Session goes first. Only in between is the Receiver attached to the Reader and uses the
 * Ice: an Ice may be freed as soon as it stops. All of it runs in the thread of the Ice, which
 * alone uses the Demuxer: the Receiver also asks the publisher for the keyframe the Reader awaits.
 */
class NX_WEBRTC_API Receiver: public AbstractIceDelegate
{
public:
    Receiver(Session* session, std::shared_ptr<Reader> reader);

    // From AbstractIceDelegate.
    virtual bool start(Ice& ice, const Dtls& dtls) override final;
    virtual void stop() override final;
    virtual bool onSrtp(std::vector<uint8_t> buffer) override final;
    virtual void onDataChannelString(const std::string& data, int streamId) override final;
    virtual void onDataChannelBinary(const std::string& data, int streamId) override final;

    Reader* reader() const { return m_reader.get(); }

private:
    void requestKeyframe();

private:
    Session* m_session = nullptr;
    Ice* m_ice = nullptr; //< Set while started.
    const std::shared_ptr<Reader> m_reader;
    nx::utils::ElapsedTimer m_keyframeRequestTimer;
};

} // namespace nx::webrtc
