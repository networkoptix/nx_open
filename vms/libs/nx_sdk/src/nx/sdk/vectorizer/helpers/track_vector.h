// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <nx/sdk/helpers/ref_countable.h>
#include <nx/sdk/vectorizer/i_track_vector.h>

namespace nx::sdk::vectorizer {

class TrackVector: public RefCountable<ITrackVector>
{
public:
    TrackVector(int64_t timestampUs, std::vector<float> vector):
        m_timestampUs(timestampUs),
        m_vector(std::move(vector))
    {
    }

    virtual int64_t timestampUs() const override { return m_timestampUs; }
    virtual const float* vectorData() const override { return m_vector.data(); }

private:
    const int64_t m_timestampUs;
    const std::vector<float> m_vector;
};

class PooledVector: public RefCountable<IPooledVector>
{
public:
    PooledVector(std::string marker, std::vector<float> vector, std::string state = {}):
        m_marker(std::move(marker)),
        m_vector(std::move(vector)),
        m_state(std::move(state))
    {
    }

    virtual const char* marker() const override { return m_marker.c_str(); }
    virtual const float* vectorData() const override { return m_vector.data(); }
    virtual const char* state() const override { return m_state.c_str(); }

private:
    const std::string m_marker;
    const std::vector<float> m_vector;
    const std::string m_state;
};

} // namespace nx::sdk::vectorizer
