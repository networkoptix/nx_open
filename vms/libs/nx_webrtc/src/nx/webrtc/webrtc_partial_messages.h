// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "webrtc_utils.h"

namespace nx::webrtc {

/**
 * Reassembles the data channel messages a peer sends in parts with the deprecated PPIDs, see
 * RFC 8831, section 6.6. The parts of a message are kept apart for each stream and kind, as the
 * peer may send on several channels at a time. The peer is also free to send parts without end,
 * so a message larger than `maxSize` is dropped up to its last part, and so is one whose parts
 * would make those of all the messages being received outgrow `maxSize`.
 */
class NX_WEBRTC_API PartialMessages
{
public:
    enum class Kind
    {
        string,
        binary,
    };

    explicit PartialMessages(size_t maxSize = kSctpMaxMessageSize);

    /** Adds a part, and takes the whole message out once the `last` one completes it. */
    std::optional<std::string> add(Kind kind, int streamId, std::string_view part, bool last);

    /** Drops the message a part dropped as too large belongs to, up to its last part. */
    void drop(Kind kind, int streamId, bool last);

    /** Forgets the message being received, as an empty one does. */
    void erase(Kind kind, int streamId);

    /** Forgets the messages being received on a closed stream. */
    void eraseStream(int streamId);

    size_t size() const { return m_size; } //< Of all the parts kept.

private:
    struct Message
    {
        std::string data;
        bool discarding = false; //< Set while the rest of a too large message is being skipped.
    };

    std::optional<std::string> take(
        Kind kind, int streamId, std::optional<std::string_view> part, bool last);

private:
    const size_t m_maxSize;
    std::map<std::pair<int, Kind>, Message> m_messages;
    size_t m_size = 0;
};

} // namespace nx::webrtc
