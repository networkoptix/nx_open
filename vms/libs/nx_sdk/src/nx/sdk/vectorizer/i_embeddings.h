// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/interface.h>

namespace nx::sdk::vectorizer {

/**
 * A batch of embedding vectors produced by a Text Vectorizer for a batch of inputs.
 *
 * The vectors are stored contiguously in the row-major order: the vector for the input having the
 * zero-based index `i` starts at `data() + i * dimension()`. Being an array of float32 in the
 * native byte order, each vector matches the serialized form which
 * nx::sdk::analytics::IObjectTrackBestShotPacket::vectorData() is expected to provide, so no
 * conversion is needed on the little-endian platforms - the only ones supported by the VMS.
 */
class IEmbeddings: public Interface<IEmbeddings>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IEmbeddings"); }

    /**
     * @return Id of the model which has produced the vectors - the same value which
     *     IVectorizer::modelId() returned when the request was accepted. Never null, never empty.
     */
    virtual const char* modelId() const = 0;

    /**
     * @return Number of vectors, which is always equal to the number of inputs in the respective
     *     request.
     */
    virtual int count() const = 0;

    /**
     * @return Number of components in each of the vectors, which is always equal to
     *     IVectorizer::dimension(). Always positive.
     */
    virtual int dimension() const = 0;

    /** @return Pointer to an array of count() * dimension() floats. Never null. */
    virtual const float* data() const = 0;

    /**
     * The similarity below which a stored vector is not worth showing as a match for this query.
     * Only the module can tell: what a given cosine similarity means is a property of the model,
     * and of how it was trained, which the Server has no way of knowing.
     *
     * @return The threshold as a cosine similarity, or any value not greater than -1 to say that
     *     the module has no opinion and the Server should apply no threshold. -1 is the lowest
     *     similarity two vectors can have, so it admits everything anyway.
     */
    virtual float scoreThreshold() const = 0;
};
using IEmbeddings0 = IEmbeddings;

} // namespace nx::sdk::vectorizer
