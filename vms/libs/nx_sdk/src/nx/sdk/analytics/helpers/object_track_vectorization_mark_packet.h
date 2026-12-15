// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <vector>

#include <nx/sdk/analytics/i_object_track_vectorization_mark_packet.h>
#include <nx/sdk/helpers/ref_countable.h>

namespace nx::sdk::analytics {

class ObjectTrackVectorizationMarkPacket: public RefCountable<IObjectTrackVectorizationMarkPacket>
{
public:
    ObjectTrackVectorizationMarkPacket(Uuid trackId = Uuid(),
        int64_t timestampUs = -1,
        Rect boundingBox = Rect(),
        const std::string& objectType = "");

    virtual int64_t timestampUs() const override;
    virtual void getTrackId(Uuid* outValue) const override;
    virtual void getBoundingBox(Rect* outValue) const override;
    virtual const char* objectType() const override;
    virtual const char* imageUrl() const override;
    virtual const char* imageData() const override;
    virtual int imageDataSize() const override;
    virtual const char* imageDataFormat() const override;
    virtual Flags flags() const override;

    /** See IObjectTrackVectorizationMarkPacket::trackId(). */
    void setTrackId(const Uuid& trackId);

    /** See IObjectTrackVectorizationMarkPacket::timestampUs(). */
    void setTimestampUs(int64_t timestampUs);

    /** See IObjectTrackVectorizationMarkPacket::boundingBox(). */
    void setBoundingBox(const Rect& boundingBox);

    /** See IObjectTrackVectorizationMarkPacket::objectType(). */
    void setObjectType(std::string objectType);

    /** See IObjectTrackVectorizationMarkPacket::imageUrl(). */
    void setImageUrl(std::string imageUrl);

    /**
     * Stores image binary data - calls setImageDataFormat() and setImageData().
     * @param imageDataFormat See IObjectTrackVectorizationMarkPacket::imageDataFormat().
     */
    void setImage(std::string imageDataFormat, std::vector<char> imageData);

    /** See IObjectTrackVectorizationMarkPacket::flags(). */
    void setFlags(Flags flags);

private:
    Uuid m_trackId;
    Flags m_flags = Flags::none;
    int64_t m_timestampUs = 0;
    Rect m_boundingBox;
    std::string m_objectType;

    std::string m_imageUrl;
    std::vector<char> m_imageData;
    std::string m_imageDataFormat;
};

} // namespace nx::sdk::analytics
