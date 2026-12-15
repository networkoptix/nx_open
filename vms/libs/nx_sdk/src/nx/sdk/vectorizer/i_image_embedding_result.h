// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/i_list.h>
#include <nx/sdk/interface.h>
#include <nx/sdk/result.h>

#include "i_image_embedding.h"

namespace nx::sdk::vectorizer {

/**
 * The result for one frame of an IVisionVectorizer::evaluateRegions() request: a vector for every
 * region of the frame, or an error for the frame as a whole - never a mix of the two.
 */
class IImageEmbeddingResult: public Interface<IImageEmbeddingResult>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IImageEmbeddingResult"); }

    /** @return ErrorCode::noError if the frame was vectorized. */
    virtual ErrorCode errorCode() const = 0;

    /**
     * @return Null if the frame was vectorized; otherwise a non-empty description of why it was
     *     not. Valid for the lifetime of this object.
     */
    virtual const char* errorMessage() const = 0;

    /**
     * @return Null on an error; otherwise one vector per region of the frame, in the order of
     *     IFrameRegions::regions().
     */
    virtual const IList<IImageEmbedding>* embeddings() const = 0;
};
using IImageEmbeddingResult0 = IImageEmbeddingResult;

} // namespace nx::sdk::vectorizer
