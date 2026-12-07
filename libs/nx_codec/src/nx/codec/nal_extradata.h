// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <cstdint>
#include <vector>

#include <nx/codec/nal_units.h>

namespace nx::media::nal {

/**
 * Parses SPS and PPS NAL units out of an H.264 AVCDecoderConfigurationRecord (avcC). The
 * returned units point into extraData. Returns an empty vector if extraData is not an avcC.
 */
NX_CODEC_API std::vector<NalUnitInfo> readH264NalUnitsFromExtraData(
    const uint8_t* extraData, int extraDataSize);

NX_CODEC_API std::vector<uint8_t> readH264SeqHeaderFromExtraData(const uint8_t* extraData, int extraDataSize);
NX_CODEC_API std::vector<uint8_t> readH265SeqHeaderFromExtraData(const uint8_t* extraData, int extraDataSize);

} // namespace nx::media::nal
