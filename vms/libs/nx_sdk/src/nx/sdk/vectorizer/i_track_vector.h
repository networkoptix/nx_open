// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <cstdint>

#include <nx/sdk/interface.h>

namespace nx::sdk::vectorizer {

/**
 * A vector the Vision Vectorizer produced for one frame of an Object Track - an input of
 * IVisionVectorizer::poolTrackVectors().
 */
class ITrackVector: public Interface<ITrackVector>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::ITrackVector"); }

    /** @return Timestamp of the frame, in microseconds. */
    virtual int64_t timestampUs() const = 0;

    /** @return Pointer to IVectorizer::dimension() floats. Never null. */
    virtual const float* vectorData() const = 0;
};
using ITrackVector0 = ITrackVector;

/**
 * A vector representing an Object Track - an output of IVisionVectorizer::poolTrackVectors(), and
 * an input of its next call for the Track.
 */
class IPooledVector: public Interface<IPooledVector>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IPooledVector"); }

    /**
     * @return How the vector was obtained, e.g. "avg", "min" or "max". Never null, may be empty.
     *     Only for debugging, and to tell the vectors of the same Track apart where they are
     *     stored: the Server attaches no meaning to it.
     */
    virtual const char* marker() const = 0;

    /** @return Pointer to IVectorizer::dimension() floats. Never null. */
    virtual const float* vectorData() const = 0;

    /**
     * @return What the module needs to pool more vectors into this one, e.g. the count of the
     *     vectors it averages; the Server stores it and gives it back with the vector. Never null,
     *     may be empty.
     */
    virtual const char* state() const = 0;
};
using IPooledVector0 = IPooledVector;

} // namespace nx::sdk::vectorizer
