// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/analytics/i_metadata_packet.h>
#include <nx/sdk/analytics/rect.h>
#include <nx/sdk/interface.h>

namespace nx::sdk::analytics {

/**
 * Marks a frame of an Object Track as one to be vectorized, independently of its Best Shot: the
 * Server reads the frame from the archive and sends it, in full, to the Vectorizer module - the
 * image this packet may carry is only for a stream the archive will never have (recording off),
 * and then it must be the full frame, not a crop, in the orientation of boundingBox(): rotated
 * by the frame rotation of the camera, as uncompressed frames come to the Engine, unless the
 * Engine has the keepObjectBoundingBoxRotation capability - then not rotated.
 */
class IObjectTrackVectorizationMarkPacket:
    public Interface<IObjectTrackVectorizationMarkPacket, IMetadataPacket0>
{
public:
    static auto interfaceId()
    {
        return makeId("nx::sdk::analytics::IObjectTrackVectorizationMarkPacket");
    }

    /**
     * @return Timestamp of the marked frame, in microseconds. Must be a positive value.
     */
    virtual int64_t timestampUs() const override = 0;

    /** Called by trackId() */
protected:
    virtual void getTrackId(Uuid* outValue) const = 0;
    /** @return Id of the Track the marked frame belongs to. */
public:
    Uuid trackId() const
    {
        Uuid value;
        getTrackId(&value);
        return value;
    }

    /** Called by boundingBox() */
protected:
    virtual void getBoundingBox(Rect* outValue) const = 0;
    /** @return Bounding box of the object on the marked frame. */
public:
    Rect boundingBox() const
    {
        Rect value;
        getBoundingBox(&value);
        return value;
    }

    /**
     * @return The kind of object the bounding box encloses, e.g. "nx.base.Person". Never null,
     *     never empty.
     */
    virtual const char* objectType() const = 0;

    /**
     * @return HTTP or HTTPS URL of the frame, for a stream the archive will not have. Only JPEG,
     *     PNG and TIFF images are supported. Null when the frame is to be read from the archive.
     */
    virtual const char* imageUrl() const = 0;

    /**
     * @return Pointer to the full-frame image data, for a stream the archive will not have. Must
     *     return null if an image URL is provided or the frame is to be read from the archive.
     */
    virtual const char* imageData() const = 0;

    /** @return Size of the image data array in bytes. */
    virtual int imageDataSize() const = 0;

    /**
     * @return Format of the image provided via imageData(): one of "image/jpeg", "image/png",
     *     "image/tiff". Null if no image data is provided.
     */
    virtual const char* imageDataFormat() const = 0;

    virtual Flags flags() const = 0;
};
using IObjectTrackVectorizationMarkPacket0 = IObjectTrackVectorizationMarkPacket;

} // namespace nx::sdk::analytics
