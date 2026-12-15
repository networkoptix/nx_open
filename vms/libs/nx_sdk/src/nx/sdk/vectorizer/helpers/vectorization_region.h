// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <string>
#include <utility>

#include <nx/sdk/helpers/ref_countable.h>
#include <nx/sdk/vectorizer/i_vectorization_region.h>

namespace nx::sdk::vectorizer {

class VectorizationRegion: public RefCountable<IVectorizationRegion>
{
public:
    VectorizationRegion(Uuid trackId, Rect boundingBox, std::string objectType = {}):
        m_trackId(trackId),
        m_boundingBox(boundingBox),
        m_objectType(std::move(objectType))
    {
    }

    virtual const char* objectType() const override { return m_objectType.c_str(); }

protected:
    virtual void getBoundingBox(Rect* outValue) const override { *outValue = m_boundingBox; }
    virtual void getTrackId(Uuid* outValue) const override { *outValue = m_trackId; }

private:
    const Uuid m_trackId;
    const Rect m_boundingBox;
    const std::string m_objectType;
};

} // namespace nx::sdk::vectorizer
