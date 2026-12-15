// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/interface.h>

namespace nx::sdk::vectorizer {

/**
 * An encoded video frame carrying one or more regions to be vectorized - see IFrameRegions.
 *
 * The data conventions intentionally coincide with the ones of
 * nx::sdk::analytics::IObjectTrackBestShotPacket, so that a frame can be handed over to a
 * Vectorizer without being recoded.
 */
class IImage: public Interface<IImage>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IImage"); }

    /** @return Pointer to the image data. Never null. */
    virtual const char* imageData() const = 0;

    /** @return Size of the image data array in bytes. Always positive. */
    virtual int imageDataSize() const = 0;

    /**
     * @return Format of the image provided via imageData(). Contains one of the following values:
     *     "image/jpeg", "image/png", "image/tiff", "image/bmp". Never null.
     */
    virtual const char* imageDataFormat() const = 0;
};
using IImage0 = IImage;

} // namespace nx::sdk::vectorizer
