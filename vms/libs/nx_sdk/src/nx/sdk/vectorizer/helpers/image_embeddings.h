// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <string>
#include <utility>
#include <vector>

#include <nx/sdk/helpers/list.h>
#include <nx/sdk/helpers/ref_countable.h>
#include <nx/sdk/ptr.h>
#include <nx/sdk/vectorizer/i_image_embeddings.h>

namespace nx::sdk::vectorizer {

class ImageEmbedding: public RefCountable<IImageEmbedding>
{
public:
    ImageEmbedding(Uuid trackId, std::vector<float> vector):
        m_trackId(trackId),
        m_vector(std::move(vector))
    {
    }

    virtual const float* vectorData() const override { return m_vector.data(); }

protected:
    virtual void getTrackId(Uuid* outValue) const override { *outValue = m_trackId; }

private:
    const Uuid m_trackId;
    const std::vector<float> m_vector;
};

class ImageEmbeddingResult: public RefCountable<IImageEmbeddingResult>
{
public:
    explicit ImageEmbeddingResult(Ptr<List<IImageEmbedding>> embeddings):
        m_errorCode(ErrorCode::noError),
        m_embeddings(std::move(embeddings))
    {
    }

    ImageEmbeddingResult(ErrorCode errorCode, std::string errorMessage):
        m_errorCode(errorCode),
        m_errorMessage(std::move(errorMessage))
    {
    }

    virtual ErrorCode errorCode() const override { return m_errorCode; }

    virtual const char* errorMessage() const override
    {
        return m_embeddings ? nullptr : m_errorMessage.c_str();
    }

    virtual const IList<IImageEmbedding>* embeddings() const override
    {
        return m_embeddings.get();
    }

private:
    const ErrorCode m_errorCode;
    const std::string m_errorMessage;
    const Ptr<List<IImageEmbedding>> m_embeddings;
};

class ImageEmbeddings: public RefCountable<IImageEmbeddings>
{
public:
    ImageEmbeddings(std::string modelId, int dimension, Ptr<List<IImageEmbeddingResult>> results):
        m_modelId(std::move(modelId)),
        m_dimension(dimension),
        m_results(std::move(results))
    {
    }

    virtual const char* modelId() const override { return m_modelId.c_str(); }
    virtual int dimension() const override { return m_dimension; }
    virtual const IList<IImageEmbeddingResult>* results() const override
    {
        return m_results.get();
    }

private:
    const std::string m_modelId;
    const int m_dimension;
    const Ptr<List<IImageEmbeddingResult>> m_results;
};

} // namespace nx::sdk::vectorizer
