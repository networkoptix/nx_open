// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "webrtc_receiver.h"

#include <nx/utils/log/log.h>

#include "webrtc_demuxer.h"
#include "webrtc_session.h"

namespace nx::webrtc {

Receiver::Receiver(Session* session, std::shared_ptr<Reader> reader):
    m_session(session),
    m_reader(std::move(reader))
{
    NX_CRITICAL(m_reader, "A receiving session cannot exist without a Reader");
}

bool Receiver::start(Ice& ice, const Dtls& dtls)
{
    m_ice = &ice;
    m_session->demuxer()->setSrtpEncryptionData(dtls.encryptionData());
    m_keyframeRequestTimer.invalidate();
    m_reader->attach(this);
    return true;
}

void Receiver::stop()
{
    // The Session is left to the pool, which drops it once its ICE has been released for the
    // keep-alive timeout, as it does with a Streamer one. Dropping it here would drop whatever
    // Session has the id by then: it is derived from that of the Device, and the next publish of
    // the Device takes it. That one may also have attached its Receiver to the Reader by then,
    // and stays attached.
    m_reader->detach(this);
    m_ice = nullptr;
}

void Receiver::requestKeyframe()
{
    // Repeated while no keyframe comes, as the request may be lost on its way.
    static constexpr std::chrono::milliseconds kRequestInterval(200);
    if (!m_keyframeRequestTimer.hasExpired(kRequestInterval))
        return;
    m_keyframeRequestTimer.restart();

    // None if the publisher sends no video, e.g. its video m-line is inactive.
    const Track* track = m_session->tracks()->videoTrack(nx::Uuid());
    if (!track)
    {
        NX_VERBOSE(this, "No video track to request a keyframe for");
        return;
    }

    NX_DEBUG(this, "Send RTCP FIR into source");
    auto output = m_session->demuxer()->getRtcpFirPacket(track->ssrc);
    if (output.size() != 0)
        m_ice->writePacket(output.data(), output.size(), /*foreground*/ false);
}

bool Receiver::onSrtp(std::vector<uint8_t> buffer)
{
    if (!m_ice)
    {
        // SRTP can arrive before onDataChannelOpened() calls start(): the streaming
        // stage and the data-channel-open event are independent. Until start() runs
        // we have neither the SRTP decryptor nor the ICE transport to reply on, so
        // drop the packet rather than process undecrypted data or write via a null
        // m_ice (the latter now happens on the first video packet via TWCC feedback).
        NX_VERBOSE(this, "Dropping SRTP packet received before start()");
        return true;
    }
    if (!m_session->demuxer()->processData((const char*) buffer.data(), buffer.size()))
    {
        NX_VERBOSE(this, "Failed to process SRTP data with size %1", buffer.size());
        return false;
    }
    while (true)
    {
        nx::Buffer output = m_session->demuxer()->getNextOutput();
        if (output.size() == 0)
            break;
        m_ice->writePacket(output.data(), output.size(), /*foreground*/ false);
    }
    bool keyframeAwaited = false;
    while (true)
    {
        QnAbstractMediaDataPtr media = m_session->demuxer()->getNextFrame();
        if (!media)
            break;
        NX_VERBOSE(this, "New data from demuxer: %1", media);
        if (!m_reader->pushFrame(std::move(media)))
            keyframeAwaited = true;
    }
    if (keyframeAwaited)
        requestKeyframe();
    return true;
}

void Receiver::onDataChannelString(const std::string& /*data*/, int /*streamId*/)
{
    // Nop.
}

void Receiver::onDataChannelBinary(const std::string& /*data*/, int /*streamId*/)
{
    // Nop.
}

} // namespace nx::webrtc
