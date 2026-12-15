// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <string>
#include <utility>

#include <nx/sdk/helpers/ref_countable.h>
#include <nx/sdk/vectorizer/i_image.h>

namespace nx::sdk::vectorizer {

class Image: public RefCountable<IImage>
{
public:
    Image(std::string imageData, std::string imageDataFormat):
        m_imageData(std::move(imageData)),
        m_imageDataFormat(std::move(imageDataFormat))
    {
    }

    virtual const char* imageData() const override { return m_imageData.data(); }
    virtual int imageDataSize() const override { return static_cast<int>(m_imageData.size()); }
    virtual const char* imageDataFormat() const override { return m_imageDataFormat.c_str(); }

private:
    const std::string m_imageData;
    const std::string m_imageDataFormat;
};

} // namespace nx::sdk::vectorizer
