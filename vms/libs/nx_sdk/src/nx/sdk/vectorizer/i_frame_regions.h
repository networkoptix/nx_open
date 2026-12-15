// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/i_list.h>
#include <nx/sdk/interface.h>

#include "i_image.h"
#include "i_vectorization_region.h"

namespace nx::sdk::vectorizer {

/** One video frame and the regions marked on it, as submitted to evaluateRegions(). */
class IFrameRegions: public Interface<IFrameRegions>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IFrameRegions"); }

    /** @return The whole video frame the regions below are on. Never null. */
    virtual const IImage* frame() const = 0;

    /** @return Regions marked on frame(). Never null, never empty. */
    virtual const IList<IVectorizationRegion>* regions() const = 0;
};
using IFrameRegions0 = IFrameRegions;

} // namespace nx::sdk::vectorizer
