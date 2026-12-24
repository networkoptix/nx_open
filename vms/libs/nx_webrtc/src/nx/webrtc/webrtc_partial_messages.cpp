// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "webrtc_partial_messages.h"

#include <nx/utils/log/log.h>

namespace nx::webrtc {

PartialMessages::PartialMessages(size_t maxSize): m_maxSize(maxSize)
{
}

std::optional<std::string> PartialMessages::add(
    Kind kind, int streamId, std::string_view part, bool last)
{
    return take(kind, streamId, part, last);
}

void PartialMessages::drop(Kind kind, int streamId, bool last)
{
    take(kind, streamId, /*part*/ std::nullopt, last);
}

void PartialMessages::erase(Kind kind, int streamId)
{
    if (const auto it = m_messages.find({streamId, kind}); it != m_messages.end())
    {
        m_size -= it->second.data.size();
        m_messages.erase(it);
    }
}

void PartialMessages::eraseStream(int streamId)
{
    erase(Kind::string, streamId);
    erase(Kind::binary, streamId);
}

std::optional<std::string> PartialMessages::take(
    Kind kind, int streamId, std::optional<std::string_view> part, bool last)
{
    const auto it = m_messages.try_emplace({streamId, kind}).first;
    Message& message = it->second;
    const bool tooLarge = !part || message.data.size() + part->size() > m_maxSize
        || (!last && m_size + part->size() > m_maxSize);
    if (!message.discarding && tooLarge)
    {
        NX_DEBUG(this, "Drop a message of stream %1 larger than %2 bytes", streamId, m_maxSize);
        m_size -= message.data.size();
        message = {.discarding = true};
    }

    if (!last)
    {
        if (!message.discarding)
        {
            message.data += *part;
            m_size += part->size();
        }
        return std::nullopt;
    }

    std::optional<std::string> result;
    if (!message.discarding)
        result = message.data + std::string(*part);
    m_size -= message.data.size();
    m_messages.erase(it);
    return result;
}

} // namespace nx::webrtc
