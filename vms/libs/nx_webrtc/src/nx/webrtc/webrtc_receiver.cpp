// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "webrtc_receiver.h"

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include "webrtc_demuxer.h"
#include "webrtc_session.h"
#include "webrtc_session_pool.h"

namespace nx::webrtc {

Receiver::Receiver(Session* session): m_session(session)
{
}

Receiver::~Receiver()
{
    NX_ASSERT(!m_session->reader() || !m_session->reader()->isStarted());
}

bool Receiver::start(Ice* ice, Dtls* dtls)
{
    NX_ASSERT(ice);
    if (!NX_ASSERT(m_session->reader(), "A receiving session must have a Reader"))
        return false;

    m_ice = ice;

    m_session->demuxer()->setSrtpEncryptionData(dtls->encryptionData());
    m_session->reader()->onKeyframeNeeded(
        [this]()
        {
            NX_DEBUG(this, "Send RTCP FIR into source");
            auto output = m_session->demuxer()->getRtcpFirPacket(
                m_session->tracks()->videoTrack(nx::Uuid())->ssrc);
            if (output.size() != 0)
                m_ice->writePacket(output.data(), output.size(), /*foreground*/ false);
        });

    m_session->reader()->start();
    return true;
}

void Receiver::stop()
{
    if (m_session->reader())
        m_session->reader()->stop();

    // Dangerous, object can be destroyed after this call.
    m_session->sessionPool()->drop(m_session->id());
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
    while (true)
    {
        QnAbstractMediaDataPtr media = m_session->demuxer()->getNextFrame();
        if (!media)
            break;
        NX_VERBOSE(this, "New data from demuxer: %1", media);
        m_session->reader()->pushFrame(std::move(media));
    }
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

Ice* Receiver::ice()
{
    NX_ASSERT(m_ice);
    return m_ice;
}

} // namespace nx::webrtc
