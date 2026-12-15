// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/i_list.h>
#include <nx/sdk/interface.h>

#include "i_image_embedding_result.h"

namespace nx::sdk::vectorizer {

/**
 * Results produced by a Vision Vectorizer for a batch of frames (see
 * IVisionVectorizer::evaluateRegions()).
 *
 * There is exactly one result per input frame, in the same order, so one malformed frame does not
 * discard the vectors produced for the others.
 */
class IImageEmbeddings: public Interface<IImageEmbeddings>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IImageEmbeddings"); }

    /** @return Id of the model which produced the vectors. Never null, never empty. */
    virtual const char* modelId() const = 0;

    /** @return Number of components in every vector. Always positive. */
    virtual int dimension() const = 0;

    /** @return One result per requested frame. Never null. */
    virtual const IList<IImageEmbeddingResult>* results() const = 0;
};
using IImageEmbeddings0 = IImageEmbeddings;

} // namespace nx::sdk::vectorizer
