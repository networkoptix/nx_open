// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include "webrtc_consumer.h"
#include "webrtc_ice.h"

namespace nx::webrtc {

class NX_WEBRTC_API Streamer: public AbstractIceDelegate
{
public:
    Streamer(Session* session);

    // From AbstractIceDelegate.
    virtual bool start(Ice& ice, const Dtls& dtls) override final;
    virtual void stop() override final;
    virtual bool onSrtp(std::vector<uint8_t> buffer) override final;
    virtual void onDataChannelString(const std::string& data, int streamId) override final;
    virtual void onDataChannelBinary(const std::string& data, int streamId) override final;
    virtual ~Streamer() override;

    // Interface for Consumer.
    Ice* ice();
    // The messages below name the stream they are of, and its Device.
    void sendTimestamp(nx::Uuid streamId, int64_t timestampUs, uint32_t rtpTimestamp);
    void handleStreamStatus(nx::Uuid streamId, Consumer::StreamStatus result);

    std::string idForToStringFromPtr() const;

private:
    void updateMetrics(int value);

private:
    Session* m_session = nullptr;
    Ice* m_ice = nullptr;
    IceCandidate::Filter m_iceType = IceCandidate::Filter::None;
};

} // namespace nx::webrtc
