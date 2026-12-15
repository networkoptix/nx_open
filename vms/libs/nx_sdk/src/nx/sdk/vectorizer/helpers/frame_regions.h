// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <utility>

#include <nx/sdk/helpers/ref_countable.h>
#include <nx/sdk/i_list.h>
#include <nx/sdk/ptr.h>
#include <nx/sdk/vectorizer/i_frame_regions.h>
#include <nx/sdk/vectorizer/i_image.h>
#include <nx/sdk/vectorizer/i_vectorization_region.h>

namespace nx::sdk::vectorizer {

class FrameRegions: public RefCountable<IFrameRegions>
{
public:
    FrameRegions(Ptr<IImage> frame, Ptr<IList<IVectorizationRegion>> regions):
        m_frame(std::move(frame)),
        m_regions(std::move(regions))
    {
    }

    virtual const IImage* frame() const override { return m_frame.get(); }
    virtual const IList<IVectorizationRegion>* regions() const override { return m_regions.get(); }

private:
    const Ptr<IImage> m_frame;
    const Ptr<IList<IVectorizationRegion>> m_regions;
};

} // namespace nx::sdk::vectorizer
