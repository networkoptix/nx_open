// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "object_track_vectorization_mark_packet.h"

namespace nx::sdk::analytics {

ObjectTrackVectorizationMarkPacket::ObjectTrackVectorizationMarkPacket(
    Uuid trackId, int64_t timestampUs, Rect boundingBox, const std::string& objectType):
    m_trackId(trackId),
    m_timestampUs(timestampUs),
    m_boundingBox(boundingBox),
    m_objectType(objectType)
{
}

int64_t ObjectTrackVectorizationMarkPacket::timestampUs() const
{
    return m_timestampUs;
}

void ObjectTrackVectorizationMarkPacket::getTrackId(Uuid* outValue) const
{
    *outValue = m_trackId;
}

void ObjectTrackVectorizationMarkPacket::getBoundingBox(Rect* outValue) const
{
    *outValue = m_boundingBox;
}

const char* ObjectTrackVectorizationMarkPacket::objectType() const
{
    return m_objectType.c_str();
}

const char* ObjectTrackVectorizationMarkPacket::imageUrl() const
{
    return m_imageUrl.empty() ? nullptr : m_imageUrl.c_str();
}

const char* ObjectTrackVectorizationMarkPacket::imageData() const
{
    return m_imageData.empty() ? nullptr : m_imageData.data();
}

int ObjectTrackVectorizationMarkPacket::imageDataSize() const
{
    return (int) m_imageData.size();
}

const char* ObjectTrackVectorizationMarkPacket::imageDataFormat() const
{
    return m_imageDataFormat.empty() ? nullptr : m_imageDataFormat.c_str();
}

ObjectTrackVectorizationMarkPacket::Flags ObjectTrackVectorizationMarkPacket::flags() const
{
    return m_flags;
}

void ObjectTrackVectorizationMarkPacket::setTrackId(const Uuid& trackId)
{
    m_trackId = trackId;
}

void ObjectTrackVectorizationMarkPacket::setTimestampUs(int64_t timestampUs)
{
    m_timestampUs = timestampUs;
}

void ObjectTrackVectorizationMarkPacket::setBoundingBox(const Rect& boundingBox)
{
    m_boundingBox = boundingBox;
}

void ObjectTrackVectorizationMarkPacket::setObjectType(std::string objectType)
{
    m_objectType = std::move(objectType);
}

void ObjectTrackVectorizationMarkPacket::setImageUrl(std::string imageUrl)
{
    m_imageUrl = std::move(imageUrl);
}

void ObjectTrackVectorizationMarkPacket::setImage(
    std::string imageDataFormat, std::vector<char> imageData)
{
    m_imageDataFormat = std::move(imageDataFormat);
    m_imageData = std::move(imageData);
}

void ObjectTrackVectorizationMarkPacket::setFlags(Flags flags)
{
    m_flags = flags;
}

} // namespace nx::sdk::analytics
