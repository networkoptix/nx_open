// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <string>
#include <vector>

#include <nx/kit/test.h>

#include <nx/sdk/helpers/error.h>
#include <nx/sdk/helpers/list.h>
#include <nx/sdk/helpers/ref_countable.h>
#include <nx/sdk/helpers/string.h>
#include <nx/sdk/helpers/uuid_helper.h>
#include <nx/sdk/ptr.h>
#include <nx/sdk/vectorizer/entry_point.h>
#include <nx/sdk/vectorizer/helpers/frame_regions.h>
#include <nx/sdk/vectorizer/helpers/image_embeddings.h>
#include <nx/sdk/vectorizer/helpers/track_vector.h>
#include <nx/sdk/vectorizer/helpers/vectorization_region.h>
#include <nx/sdk/vectorizer/i_embeddings.h>
#include <nx/sdk/vectorizer/i_frame_regions.h>
#include <nx/sdk/vectorizer/i_image.h>
#include <nx/sdk/vectorizer/i_text_vectorizer.h>
#include <nx/sdk/vectorizer/i_vectorizer_module.h>
#include <nx/sdk/vectorizer/i_vision_vectorizer.h>

namespace nx::sdk::vectorizer::test {

static constexpr char kModelId[] = "test-model";
static constexpr int kDimension = 4;
static constexpr float kScoreThreshold = 0.25F;

class Image: public RefCountable<IImage>
{
public:
    Image(std::string data, std::string format):
        m_data(std::move(data)),
        m_format(std::move(format))
    {
    }

    virtual const char* imageData() const override { return m_data.c_str(); }
    virtual int imageDataSize() const override { return (int) m_data.size(); }
    virtual const char* imageDataFormat() const override { return m_format.c_str(); }

private:
    const std::string m_data;
    const std::string m_format;
};

class Embeddings: public RefCountable<IEmbeddings>
{
public:
    Embeddings(std::string modelId, int count, int dimension, std::vector<float> data):
        m_modelId(std::move(modelId)),
        m_count(count),
        m_dimension(dimension),
        m_data(std::move(data))
    {
    }

    virtual const char* modelId() const override { return m_modelId.c_str(); }
    virtual int count() const override { return m_count; }
    virtual int dimension() const override { return m_dimension; }
    virtual const float* data() const override { return m_data.data(); }
    virtual float scoreThreshold() const override { return kScoreThreshold; }

private:
    const std::string m_modelId;
    const int m_count;
    const int m_dimension;
    const std::vector<float> m_data;
};

/** Produces a vector per input, filled with the input's size, so tests can tell them apart. */
class VisionVectorizer: public RefCountable<IVisionVectorizer>
{
public:
    virtual const char* modelId() const override { return kModelId; }
    virtual int dimension() const override { return kDimension; }

protected:
    /** Fails a frame whose data is "bad" as a whole; vectorizes every region of the others. */
    virtual void doEvaluateRegions(
        Result<const IImageEmbeddings*>* outResult, const IList<IFrameRegions>* frames) override
    {
        auto results = makePtr<List<IImageEmbeddingResult>>();
        for (int i = 0; i < frames->count(); ++i)
        {
            const auto frame = frames->at(i);
            const auto image = frame->frame();
            if (std::string(image->imageData(), image->imageDataSize()) == "bad")
            {
                results->addItem(makePtr<ImageEmbeddingResult>(
                    ErrorCode::invalidParams, "the image is broken"));
                continue;
            }

            auto embeddings = makePtr<List<IImageEmbedding>>();
            for (int j = 0; j < frame->regions()->count(); ++j)
            {
                embeddings->addItem(makePtr<ImageEmbedding>(frame->regions()->at(j)->trackId(),
                    std::vector<float>(kDimension, (float) image->imageDataSize())));
            }
            results->addItem(makePtr<ImageEmbeddingResult>(std::move(embeddings)));
        }

        *outResult = new ImageEmbeddings(kModelId, kDimension, std::move(results));
    }
};

class TextVectorizer: public RefCountable<ITextVectorizer>
{
public:
    virtual const char* modelId() const override { return kModelId; }
    virtual int dimension() const override { return kDimension; }

protected:
    virtual void doEvaluateEmbeddings(
        Result<const IEmbeddings*>* outResult, const IStringList* texts) override
    {
        std::vector<float> data;
        for (int i = 0; i < texts->count(); ++i)
            data.insert(data.end(), kDimension, (float) std::string(texts->at(i)).size());

        *outResult = new Embeddings(kModelId, texts->count(), kDimension, std::move(data));
    }
};

class StringList: public RefCountable<IStringList>
{
public:
    void addString(std::string s) { m_strings.push_back(std::move(s)); }

    virtual int count() const override { return (int) m_strings.size(); }

    virtual const char* at(int index) const override
    {
        if (index < 0 || index >= (int) m_strings.size())
            return nullptr;
        return m_strings[index].c_str();
    }

private:
    std::vector<std::string> m_strings;
};

/** Plays the role of the root object a module returns from its entry point. */
class VectorizerModule: public RefCountable<IVectorizerModule>
{
public:
    VectorizerModule(bool withVision, bool withText):
        m_withVision(withVision),
        m_withText(withText)
    {
    }

    void failVision() { m_visionFails = true; }

protected:
    virtual void doObtainVisionVectorizer(Result<IVisionVectorizer*>* outResult) override
    {
        if (m_visionFails)
        {
            *outResult = error(ErrorCode::internalError, "the model failed to load");
            return;
        }

        if (m_withVision)
            *outResult = new VisionVectorizer();
    }

    virtual void doObtainTextVectorizer(Result<ITextVectorizer*>* outResult) override
    {
        if (m_withText)
            *outResult = new TextVectorizer();
    }

private:
    const bool m_withVision;
    const bool m_withText;
    bool m_visionFails = false;
};

//-------------------------------------------------------------------------------------------------

/** One region per frame, so a region count equals the frame count used throughout this file. */
static Ptr<List<IFrameRegions>> makeFrames(const std::vector<std::string>& datas)
{
    auto frames = makePtr<List<IFrameRegions>>();
    for (const auto& data: datas)
    {
        auto regions = makePtr<List<IVectorizationRegion>>();
        regions->addItem(
            makePtr<VectorizationRegion>(UuidHelper::randomUuid(), Rect{0.0f, 0.0f, 1.0f, 1.0f}));
        frames->addItem(
            makePtr<FrameRegions>(makePtr<Image>(data, "image/jpeg"), std::move(regions)));
    }

    return frames;
}

TEST(vectorizer, moduleEntryPointSignature)
{
    ASSERT_STREQ("createNxVectorizer", VectorizerEntryPoint::kFuncName);

    VectorizerEntryPoint::Func entryPoint = []() -> IVectorizerModule*
    {
        return new VectorizerModule(true, true);
    };

    const auto module = Ptr(entryPoint());
    ASSERT_TRUE((bool) module);
    ASSERT_TRUE((bool) module->queryInterface<IVectorizerModule>());
    ASSERT_TRUE((bool) module->queryInterface<IRefCountable>());

    ASSERT_FALSE((bool) module->queryInterface<IVisionVectorizer>());
}

TEST(vectorizer, moduleProvidesOnlyTheModalitiesItHas)
{
    const auto module = makePtr<VectorizerModule>(/*withVision*/ true, /*withText*/ false);

    const auto vision = module->obtainVisionVectorizer();
    ASSERT_TRUE(vision.isOk());
    ASSERT_TRUE(vision.value() != nullptr);
    Ptr(vision.value());

    // A module which does not vectorize texts returns null, which is not an error.
    const auto text = module->obtainTextVectorizer();
    ASSERT_TRUE(text.isOk());
    ASSERT_TRUE(text.value() == nullptr);
}

TEST(vectorizer, moduleReportsAFailureToProvideAVectorizer)
{
    const auto module = makePtr<VectorizerModule>(/*withVision*/ true, /*withText*/ true);
    module->failVision();

    // "Cannot" and "does not" are different answers: the first one is an error, the second is not.
    const auto vision = module->obtainVisionVectorizer();
    ASSERT_FALSE(vision.isOk());
    ASSERT_TRUE(vision.error().errorCode() == ErrorCode::internalError);
}

TEST(vectorizer, visionVectorizerQueryInterface)
{
    const auto vectorizer = makePtr<VisionVectorizer>();

    // A Vision Vectorizer must be reachable via its own interface, via the common base interface,
    // and via IRefCountable - the Server relies on all three.
    ASSERT_TRUE((bool) vectorizer->queryInterface<IVisionVectorizer>());
    ASSERT_TRUE((bool) vectorizer->queryInterface<IVectorizer>());
    ASSERT_TRUE((bool) vectorizer->queryInterface<IRefCountable>());

    // The modalities must not be confused with each other.
    ASSERT_FALSE((bool) vectorizer->queryInterface<ITextVectorizer>());

    // queryInterface() must not leak references.
    ASSERT_EQ(1, vectorizer->refCount());
}

TEST(vectorizer, textVectorizerQueryInterface)
{
    const auto vectorizer = makePtr<TextVectorizer>();

    ASSERT_TRUE((bool) vectorizer->queryInterface<ITextVectorizer>());
    ASSERT_TRUE((bool) vectorizer->queryInterface<IVectorizer>());
    ASSERT_FALSE((bool) vectorizer->queryInterface<IVisionVectorizer>());
    ASSERT_EQ(1, vectorizer->refCount());
}

TEST(vectorizer, visionVectorizationIsSynchronous)
{
    const auto vectorizer = makePtr<VisionVectorizer>();
    const auto frames = makeFrames({"12345", "1234567"});

    // The answer is the return value: there is no handler, so there is no question of when it
    // arrives or on which thread.
    const auto result = vectorizer->evaluateRegions(frames.get());
    ASSERT_TRUE(result.isOk());

    const auto embeddings = Ptr(result.value());
    ASSERT_TRUE((bool) embeddings);
    ASSERT_STREQ(kModelId, embeddings->modelId());
    ASSERT_EQ(kDimension, embeddings->dimension());
    ASSERT_EQ(2, embeddings->results()->count());

    // One result per frame, in the order of the frames, with a vector per region of the frame.
    for (int i = 0; i < 2; ++i)
    {
        const auto frameResult = embeddings->results()->at(i);
        ASSERT_TRUE(frameResult->errorCode() == ErrorCode::noError);
        ASSERT_EQ(nullptr, frameResult->errorMessage());
        ASSERT_EQ(1, frameResult->embeddings()->count());
        ASSERT_TRUE(frameResult->embeddings()->at(0)->trackId()
            == frames->at(i)->regions()->at(0)->trackId());
    }
    ASSERT_EQ(5, (int) embeddings->results()->at(0)->embeddings()->at(0)->vectorData()[0]);
    ASSERT_EQ(7, (int) embeddings->results()->at(1)->embeddings()->at(0)->vectorData()[0]);
}

TEST(vectorizer, visionVectorizationReportsAnErrorForOneFrame)
{
    const auto vectorizer = makePtr<VisionVectorizer>();
    const auto frames = makeFrames({"12345", "bad", "1234567"});

    const auto result = vectorizer->evaluateRegions(frames.get());
    ASSERT_TRUE(result.isOk());

    const auto embeddings = Ptr(result.value());
    const auto results = embeddings->results();
    ASSERT_EQ(3, results->count());
    ASSERT_TRUE(results->at(0)->embeddings() != nullptr);
    ASSERT_TRUE(results->at(1)->embeddings() == nullptr);
    ASSERT_TRUE(results->at(1)->errorCode() == ErrorCode::invalidParams);
    ASSERT_STREQ("the image is broken", results->at(1)->errorMessage());
    ASSERT_TRUE(results->at(2)->embeddings() != nullptr);
}

TEST(vectorizer, poolingIsNotImplementedByDefault)
{
    const auto vectorizer = makePtr<VisionVectorizer>();
    auto vectors = makePtr<List<ITrackVector>>();
    vectors->addItem(makePtr<TrackVector>(/*timestampUs*/ 1, std::vector<float>(kDimension, 1)));

    const auto previous = makePtr<List<IPooledVector>>();
    const auto result =
        vectorizer->poolTrackVectors(UuidHelper::randomUuid(), previous.get(), vectors.get());
    ASSERT_FALSE(result.isOk());
    ASSERT_TRUE(result.error().errorCode() == ErrorCode::notImplemented);
}

TEST(vectorizer, textVectorization)
{
    const auto vectorizer = makePtr<TextVectorizer>();
    const auto texts = makePtr<StringList>();
    texts->addString("red car");

    const auto result = vectorizer->evaluateEmbeddings(texts.get());
    ASSERT_TRUE(result.isOk());

    const auto embeddings = Ptr(result.value());
    ASSERT_EQ(1, embeddings->count());
    ASSERT_EQ(kDimension, embeddings->dimension());
    ASSERT_EQ(7, (int) embeddings->data()[0]); //< strlen("red car").

    // Text and image vectors are comparable only when the model ids match.
    const auto visionVectorizer = makePtr<VisionVectorizer>();
    ASSERT_STREQ(visionVectorizer->modelId(), vectorizer->modelId());
    ASSERT_EQ(visionVectorizer->dimension(), vectorizer->dimension());
}

} // namespace nx::sdk::vectorizer::test
