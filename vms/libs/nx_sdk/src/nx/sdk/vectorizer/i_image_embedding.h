// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/interface.h>
#include <nx/sdk/uuid.h>

namespace nx::sdk::vectorizer {

/** The vector produced for one region of a frame - see IImageEmbeddingResult. */
class IImageEmbedding: public Interface<IImageEmbedding>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IImageEmbedding"); }

    /** Called by trackId() */
protected:
    virtual void getTrackId(Uuid* outValue) const = 0;
    /** @return IVectorizationRegion::trackId() of the region this vector is for. */
public:
    Uuid trackId() const
    {
        Uuid value;
        getTrackId(&value);
        return value;
    }

    /**
     * @return Pointer to IImageEmbeddings::dimension() floats. Never null. Valid for the lifetime
     *     of this object.
     */
    virtual const float* vectorData() const = 0;
};
using IImageEmbedding0 = IImageEmbedding;

} // namespace nx::sdk::vectorizer
