// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/interface.h>
#include <nx/sdk/uuid.h>

namespace nx::sdk::vectorizer {

/** Normalized bounding box, in the range [0..1]. */
struct Rect
{
    float x = -1;
    float y = -1;
    float width = -1;
    float height = -1;
};

/**
 * One marked region of a frame passed to IVisionVectorizer::evaluateRegions() - typically an
 * Object Track Best Shot or an explicit vectorization mark. The Server sends the whole frame, not
 * a crop, so the module decides the crop, margin and context around the region itself.
 */
class IVectorizationRegion: public Interface<IVectorizationRegion>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IVectorizationRegion"); }

    /** Called by boundingBox() */
protected:
    virtual void getBoundingBox(Rect* outValue) const = 0;
    /** @return Bounding box of the object on the frame. */
public:
    Rect boundingBox() const
    {
        Rect value;
        getBoundingBox(&value);
        return value;
    }

    /**
     * @return The kind of object the bounding box encloses, e.g. "nx.base.Person". May be empty
     *     if the Server does not know it. Never null. A module may use this to pick different
     *     internal processing per object type, while still producing vectors for a single model.
     */
    virtual const char* objectType() const = 0;

    /** Called by trackId() */
protected:
    virtual void getTrackId(Uuid* outValue) const = 0;
    /** @return Id of the Object Track the region belongs to. */
public:
    Uuid trackId() const
    {
        Uuid value;
        getTrackId(&value);
        return value;
    }
};
using IVectorizationRegion0 = IVectorizationRegion;

} // namespace nx::sdk::vectorizer
