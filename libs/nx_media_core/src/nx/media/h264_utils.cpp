// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "h264_utils.h"

#include <nx/codec/h264/picture_parameter_set.h>
#include <nx/codec/h264/sequence_parameter_set.h>
#include <nx/codec/nal_extradata.h>
#include <nx/codec/nal_units.h>
#include <nx/utils/log/log.h>
#include <nx/utils/string.h>

namespace nx::media::h264 {

namespace {

constexpr int kMaxHexDumpLength = 128;

int parseSpsId(const uint8_t* data, int size)
{
    nx::media::h264::SequenceParameterSet sps;
    sps.decodeBuffer(data, data + size);
    if (sps.deserialize() != 0)
    {
        NX_DEBUG(NX_SCOPE_TAG,
            "Failed to parse SPS: %1", nx::utils::toHex(data, std::min(size, kMaxHexDumpLength)));
        return -1;
    }
    return sps.seq_parameter_set_id;
}

int parsePpsId(const uint8_t* data, int size)
{
    nx::media::h264::PictureParameterSet pps;
    pps.decodeBuffer(data, data + size);
    if (pps.deserialize() != 0)
    {
        NX_DEBUG(NX_SCOPE_TAG,
            "Failed to parse PPS: %1", nx::utils::toHex(data, std::min(size, kMaxHexDumpLength)));
        return -1;
    }
    return pps.pic_parameter_set_id;
}

void truncateMap(std::map<int, nal::NalUnitInfo>* nals, int maxSize, const char* name)
{
    if (nals->size() > (size_t) maxSize)
    {
        NX_WARNING(NX_SCOPE_TAG, "Truncating %1 map from %2 to %3 entries",
            name, nals->size(), maxSize);
        auto it = nals->begin();
        std::advance(it, maxSize);
        nals->erase(it, nals->end());
    }
}

} // namespace

bool isExtradataInMp4Format(const QnCompressedVideoData* data)
{
    return data->context &&
        data->context->getExtradataSize() >= 7 &&
        data->context->getExtradata()[0] == 1;
}

bool extractSps(const QnCompressedVideoData* data, SequenceParameterSet& sps)
{
    std::vector<nal::NalUnitInfo> nalUnits;
    if (isExtradataInMp4Format(data))
    {
        nalUnits = nal::readH264NalUnitsFromExtraData(
            data->context->getExtradata(), data->context->getExtradataSize());
    }
    else
        nalUnits = nal::findNalUnitsAnnexB((const uint8_t*)data->data(), data->dataSize());

    for (const auto& nalu: nalUnits)
    {
        if (nx::media::h264::nalType(*nalu.data) == nuSPS)
        {
            sps.decodeBuffer(nalu.data, nalu.data + nalu.size);
            return sps.deserialize() == 0;
        }
    }
    return false;
}

std::vector<uint8_t> buildExtraDataAnnexB(const uint8_t* data, int32_t size)
{
    std::vector<uint8_t> extraData;
    std::vector<uint8_t> startcode = {0x0, 0x0, 0x0, 0x1};
    auto nalUnits = nx::media::nal::findNalUnitsAnnexB(data, size);
    for (const auto& nalu: nalUnits)
    {
        const auto nalType = nx::media::h264::nalType(*nalu.data);
        if (nalType == nuSPS || nalType == nuPPS)
        {
            extraData.insert(extraData.end(), startcode.begin(), startcode.end());
            extraData.insert(extraData.end(), nalu.data, nalu.data + nalu.size);
        }
    }
    return extraData;
}

std::vector<uint8_t> buildExtraDataMp4FromAnnexB(const uint8_t* data, int32_t size)
{
    return buildExtraDataMp4(nal::findNalUnitsAnnexB(data, size));
}

std::vector<uint8_t> buildExtraDataMp4(const std::vector<nal::NalUnitInfo>& nalUnits)
{
    std::map<int, nal::NalUnitInfo> spsMap;
    std::map<int, nal::NalUnitInfo> ppsMap;
    int brokenNalIndex = std::numeric_limits<int>::max();
    for (const auto& nalu: nalUnits)
    {
        const auto nalType = nx::media::h264::nalType(*nalu.data);
        if (nalType == nuSPS)
        {
            int id = parseSpsId(nalu.data, nalu.size);
            if (id == -1) //< Pack it anyway.
                id = --brokenNalIndex;
            spsMap[id] = nalu;
        }
        else if (nalType == nuPPS)
        {
            int id = parsePpsId(nalu.data, nalu.size);
            if (id == -1) //< Pack it anyway.
                id = --brokenNalIndex;
            ppsMap[id] = nalu;
        }
    }

    truncateMap(&spsMap, /*MaxSpsNumber*/ 31, "SPS");
    truncateMap(&ppsMap, /*MaxPpsNumber*/ 255, "PPS");

    if (spsMap.empty() || ppsMap.empty())
    {
        NX_WARNING(NX_SCOPE_TAG, "Failed to write h264 extra data, no sps/pps found");
        return std::vector<uint8_t>();
    }

    // Get extra data size.
    int extradataSize = 5; // Version, profile, profile compat, level, nal size length.
    extradataSize += 1; // Sps count.
    for(const auto& sps: spsMap)
    {
        extradataSize += sizeof(uint16_t); // Sps size.
        extradataSize += sps.second.size; // Sps data.
    }
    extradataSize += 1; // pps count
    for(const auto& pps: ppsMap)
    {
        extradataSize += sizeof(uint16_t); // Pps size.
        extradataSize += pps.second.size; // Pps data.
    }

    const auto& sps = spsMap.begin()->second;
    std::vector<uint8_t> extradata(extradataSize);
    if (sps.size < 4)
    {
        NX_WARNING(NX_SCOPE_TAG, "Invalid SPS: %1", nx::utils::toHex(sps.data, sps.size));
        return std::vector<uint8_t>();
    }

    nx::utils::BitStreamWriter bitstream(extradata.data(), extradata.data() + extradataSize);
    try
    {
        // See ISO_IEC_14496-15 AVCDecoderConfigurationRecord.
        bitstream.putBits(8, 1); // Version.
        bitstream.putBits(8, sps.data[1]); // Profile.
        bitstream.putBits(8, sps.data[2]); // Profile compat.
        bitstream.putBits(8, sps.data[3]); // Profile level.
        bitstream.putBits(8, 0xff); // 6 bits reserved(111111) + 2 bits nal size length - 1: 3(11).

        uint8_t numSps = uint8_t(spsMap.size()) | 0xe0;
        bitstream.putBits(8, numSps); // 3 bits reserved (111) + 5 bits number of sps.

        for(const auto& spsData: spsMap)
        {
            bitstream.putBits(16, spsData.second.size);
            bitstream.putBytes(spsData.second.data, spsData.second.size);
        }
        bitstream.putBits(8, ppsMap.size()); // Number of pps.
        for(const auto& ppsData: ppsMap)
        {
            bitstream.putBits(16, ppsData.second.size);
            bitstream.putBytes(ppsData.second.data, ppsData.second.size);
        }
        bitstream.flushBits();
    }
    catch(const nx::utils::BitStreamException&)
    {
        NX_ERROR(NX_SCOPE_TAG, "Failed to write extra data");
        return std::vector<uint8_t>();
    }
    return extradata;
}

} // namespace nx::media::h264
