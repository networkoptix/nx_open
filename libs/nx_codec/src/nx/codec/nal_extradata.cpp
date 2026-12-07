// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "nal_extradata.h"

#include <nx/codec/h265/hevc_decoder_configuration_record.h>
#include <nx/utils/log/log.h>

namespace nx::media::nal {

namespace {

// avcC header: version, profile, profile compatibility, level, NAL length size.
constexpr int kAvccHeaderSize = 5;

void appendNalUnit(std::vector<uint8_t>& result, const uint8_t* data, int size)
{
    result.insert(result.end(), nx::media::nal::kStartCode.begin(), nx::media::nal::kStartCode.end());
    result.insert(result.end(), data, data + size);
}

} // namespace

std::vector<NalUnitInfo> readH264NalUnitsFromExtraData(const uint8_t* extraData, int extraDataSize)
{
    std::vector<NalUnitInfo> result;
    // Header, SPS count and PPS count.
    if (!extraData || extraDataSize < kAvccHeaderSize + 2 || extraData[0] != 1)
        return result;

    const uint8_t* p = extraData + kAvccHeaderSize;
    const uint8_t* const end = extraData + extraDataSize;

    // Reads `count` NAL units, each prefixed by a 16-bit size. Empty units are skipped, so every
    // returned unit has at least its header byte.
    const auto readNalUnits = [&](int count)
    {
        for (int i = 0; i < count; ++i)
        {
            if (end - p < 2)
                return false;
            const int nalSize = (p[0] << 8) | p[1];
            p += 2;
            if (nalSize > end - p)
                return false;
            if (nalSize > 0)
                result.push_back(NalUnitInfo{p, nalSize});
            p += nalSize;
        }
        return true;
    };

    const int spsCount = *(p++) & 0x1f;
    if (!readNalUnits(spsCount) || p >= end)
        return result;

    const int ppsCount = *(p++);
    readNalUnits(ppsCount);
    return result;
}

std::vector<uint8_t> readH264SeqHeaderFromExtraData(const uint8_t* extraData, int extraDataSize)
{
    std::vector<uint8_t> result;
    if (!extraData || extraDataSize < kAvccHeaderSize || extraData[0] != 1)
        return result;

    const int lengthSizeMinusOne = extraData[4] & 0x03;
    if (lengthSizeMinusOne != 3)
    {
        NX_WARNING(NX_SCOPE_TAG, "Unsupported NAL length size: %1, TODO impl this",
            lengthSizeMinusOne + 1);
        return result;
    }

    for (const auto& nalUnit: readH264NalUnitsFromExtraData(extraData, extraDataSize))
        appendNalUnit(result, nalUnit.data, nalUnit.size);
    return result;
}

std::vector<uint8_t> readH265SeqHeaderFromExtraData(const uint8_t* extraData, int extraDataSize)
{
    std::vector<uint8_t> result;
    if (!extraData)
        return result;

    nx::media::h265::HEVCDecoderConfigurationRecord hvcc;
    if (!hvcc.read(extraData, extraDataSize))
    {
        NX_WARNING(NX_SCOPE_TAG, "Failed to parse hvcc");
        return result;
    }
    if (hvcc.lengthSizeMinusOne != 3)
    {
        NX_WARNING(NX_SCOPE_TAG, "Unsupported NAL length size: %1, TODO impl this",
            hvcc.lengthSizeMinusOne + 1);
        return result;
    }
    for (auto& vps: hvcc.vps)
        appendNalUnit(result, vps.data(), vps.size());
    for (auto& sps: hvcc.sps)
        appendNalUnit(result, sps.data(), sps.size());
    for (auto& pps: hvcc.pps)
        appendNalUnit(result, pps.data(), pps.size());
    return result;
}

} // namespace nx::media::nal
