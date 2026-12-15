# Vectorizer Modules

// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

---------------------------------------------------------------------------------------------------
## Overview

A _Vectorizer module_ lets the Server search Object Tracks by what they look like: by a text query,
such as "a man in a red jacket", or by similarity to a given Track. The module converts images and
texts into embedding vectors of a single model; the Server does everything else - it chooses the
frames, keeps the vectors, and searches them.

How it works:

1. An Analytics Integration detects objects and sends Object Tracks to the Server, as usual. A
    Track's Best Shot frame becomes a vectorization candidate by itself; an Analytics Integration
    can mark more frames of a Track with `nx::sdk::analytics::IObjectTrackVectorizationMarkPacket`.
2. The Server takes the marked frames from the archive (or the frame the Analytics Integration
    attached to the mark) and gives them, with the marked regions, to the module's Vision
    Vectorizer: `IVisionVectorizer::evaluateRegions()`.
3. The vectors of a Track's frames are reduced to the vectors representing the Track:
    `IVisionVectorizer::poolTrackVectors()`, or by default their average.
4. When a user searches by text, the Server gives the query to the module's Text Vectorizer -
    `ITextVectorizer::evaluateEmbeddings()` - and looks for the Tracks with the closest vectors.
    A search for the Tracks similar to a given one uses that Track's vector instead.

A module provides a Vision Vectorizer, a Text Vectorizer, or both. Search by text needs both, of
the same model. A module with only a Vision Vectorizer enables the search for similar Tracks.

The interfaces are declared in `src/nx/sdk/vectorizer/`; the helper classes implementing the data
interfaces are in `src/nx/sdk/vectorizer/helpers/`. A module is not an Integration: it does not
implement `nx::sdk::IIntegration`, has no manifest or settings, and is not shown in the Client.

---------------------------------------------------------------------------------------------------
## A minimal module

A module is a dynamic library which exports `createNxVectorizer()`, declared in
`nx/sdk/vectorizer/entry_point.h`. The example below provides both Vectorizers; `infer()` and
`inferText()` stand for the module's model.

```cpp
#include <vector>

#include <nx/sdk/helpers/list.h>
#include <nx/sdk/helpers/ref_countable.h>
#include <nx/sdk/vectorizer/entry_point.h>
#include <nx/sdk/vectorizer/helpers/image_embeddings.h>
#include <nx/sdk/vectorizer/i_embeddings.h>
#include <nx/sdk/vectorizer/i_vectorizer_module.h>

using namespace nx::sdk;
using namespace nx::sdk::vectorizer;

static constexpr char kModelId[] = "my-model-v1";
static constexpr int kDimension = 512;

/** @return kDimension floats for the region of the encoded frame. */
std::vector<float> infer(const IImage* frame, Rect boundingBox);

/** @return kDimension floats for the UTF-8 text. */
std::vector<float> inferText(const char* text);

class VisionVectorizer: public RefCountable<IVisionVectorizer>
{
public:
    virtual const char* modelId() const override { return kModelId; }
    virtual int dimension() const override { return kDimension; }

protected:
    virtual void doEvaluateRegions(
        Result<const IImageEmbeddings*>* outResult, const IList<IFrameRegions>* frames) override
    {
        auto results = makePtr<List<IImageEmbeddingResult>>();
        for (int i = 0; i < frames->count(); ++i)
        {
            const auto frame = frames->at(i);
            const auto regions = frame->regions();
            auto embeddings = makePtr<List<IImageEmbedding>>();
            for (int j = 0; j < regions->count(); ++j)
            {
                const auto region = regions->at(j);
                embeddings->addItem(makePtr<ImageEmbedding>(
                    region->trackId(), infer(frame->frame(), region->boundingBox())));
            }
            results->addItem(makePtr<ImageEmbeddingResult>(std::move(embeddings)));
        }
        *outResult = new ImageEmbeddings(kModelId, kDimension, results);
    }
};

class Embeddings: public RefCountable<IEmbeddings>
{
public:
    explicit Embeddings(std::vector<float> data): m_data(std::move(data)) {}

    virtual const char* modelId() const override { return kModelId; }
    virtual int count() const override { return (int) m_data.size() / kDimension; }
    virtual int dimension() const override { return kDimension; }
    virtual const float* data() const override { return m_data.data(); }
    virtual float scoreThreshold() const override { return 0.1F; }

private:
    const std::vector<float> m_data;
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
        {
            const std::vector<float> vector = inferText(texts->at(i));
            data.insert(data.end(), vector.begin(), vector.end());
        }
        *outResult = new Embeddings(std::move(data));
    }
};

class VectorizerModule: public RefCountable<IVectorizerModule>
{
protected:
    virtual void doObtainVisionVectorizer(Result<IVisionVectorizer*>* outResult) override
    {
        *outResult = new VisionVectorizer();
    }

    virtual void doObtainTextVectorizer(Result<ITextVectorizer*>* outResult) override
    {
        *outResult = new TextVectorizer(); //< Or nullptr: no search by text.
    }
};

extern "C" NX_PLUGIN_API IVectorizerModule* createNxVectorizer()
{
    return new VectorizerModule();
}
```

A failure is reported with `nx::sdk::error()` from `nx/sdk/helpers/error.h`, e.g.
`*outResult = error(ErrorCode::otherError, "The model is not loaded");`, and an unprocessable frame
with `makePtr<ImageEmbeddingResult>(ErrorCode::otherError, "...")` in place of its vectors - see
[Errors](#errors).

To try a module, put it into `plugins_vectorizer/` next to the Server executable and restart the
Server; the Server log tells whether the module is loaded, and why not - see
[Installation](#installation).

---------------------------------------------------------------------------------------------------
## Vectorizing video frames

A Track gets a vector for each of its vectorized frames: its Best Shot, and the frames an Analytics
Integration marked with `IObjectTrackVectorizationMarkPacket`. The vector an Analytics Integration
gives with a Best Shot is used instead of vectorizing the Best Shot frame if it is of the model of
the module, and is ignored otherwise.

This takes two steps of the Vision Vectorizer: `evaluateRegions()` produces the vectors of the
frames, and `poolTrackVectors()` aggregates the vectors of a Track's frames into the vectors which
represent the Track in the search.

### Frames and regions

`IVisionVectorizer::evaluateRegions()` gets a list of `IFrameRegions`: a whole frame, not a crop,
with the regions marked on it. The module decides the crop, the margin and any other context around
a region itself.

- `IImage` is an encoded image: `imageDataFormat()` is one of "image/jpeg", "image/png",
    "image/tiff" and "image/bmp". The frames the Server takes from the archive are JPEG, rotated as
    the Client shows them; a frame an Analytics Integration attached to a vectorization mark is
    passed as it was given.
- `IVectorizationRegion::boundingBox()` is normalized to [0..1] of the frame, as are the bounding
    boxes in Object metadata. Of a frame marked as a whole it is (0, 0, 1, 1).
- `IVectorizationRegion::objectType()` is the Object type id, e.g. "nx.base.Person", or empty if
    unknown. A module may process the types differently, but the vectors stay of one model.
- `IVectorizationRegion::trackId()` is the Object Track the region belongs to; the vector of the
    region carries it back.

### Frame vectors

A vector is `dimension()` float32 values in the native byte order. The Server compares vectors by
cosine similarity, so their length does not matter; only the vectors of the same `modelId()` are
compared.

`IImageEmbeddings` has one `IImageEmbeddingResult` per frame, in the order of the frames: either an
`IImageEmbedding` for every region of the frame, in the order of the regions, or an error for the
frame - see [Batching](#batching).

### Aggregating the vectors of a Track

The search does not use the vectors of the frames: it uses the vectors which represent the Track,
aggregated from them by `IVisionVectorizer::poolTrackVectors()`.

#### What the result is used for

- Every returned `IPooledVector` is a separate entry of the search index: a Track is found by the
    closest of its vectors. Returning several vectors - e.g. the average and the vectors of the
    most different frames - lets a Track which looked different over time be found by any of its
    looks.
- Where a single vector has to represent the Track - the reference of a search for the Tracks
    similar to a given one, and the Cloud - it is the first returned one.
- `IPooledVector::marker()`, e.g. "avg", only tells the vectors of the same Track apart and helps
    debugging: the Server attaches no meaning to it.

#### When it is called

The Server pools the vectors of a Track once they have waited for 30 seconds, so a Track getting
frames is pooled at most that often, and a short Track is usually pooled once. Pooling is
incremental:

- `vectors` are the vectors of the frames not pooled yet, as `ITrackVector`: the vector and the
    timestamp of the frame. Never empty.
- `previous` is what the call returned for the Track the last time, in the same order and with the
    same states; empty for a Track not pooled yet. Its vectors come back L2-normalized, as the
    index keeps them.
- The returned list replaces `previous` as a whole, and has at least one vector.

The frame vectors are not kept after pooling, so whatever a module needs to pool more vectors
later - e.g. the count of the vectors an average is of, and its norm - goes into
`IPooledVector::state()`. The Server stores the state with the vector and gives it back in
`previous`, which keeps a module stateless across Server restarts. `previous` may also hold the
vectors of an earlier pooling of the same model by something else - the Server's own average, or
an earlier version of the module - so a module checks the markers it relies on.

#### Default and errors

Implementing it is optional: if it returns `ErrorCode::notImplemented`, as the default does, the
Server stops calling it until the restart and represents every Track by the L2-normalized average
of its frame vectors, of the marker "avg".

Any other error drops the frame vectors given in this call: the Track keeps the vectors of
`previous`, or stays unsearchable if it has none. So do vectors which are not finite numbers.

#### Example: a running average

```cpp
virtual void doPoolTrackVectors(Result<const IList<IPooledVector>*>* outResult,
    const Uuid* /*trackId*/,
    const IList<IPooledVector>* previous,
    const IList<ITrackVector>* vectors) override
{
    static constexpr char kMarker[] = "mean";

    // The sum of the vectors of the frames pooled before is the mean, which comes back
    // normalized, restored by its norm and multiplied by the count; both are kept in the state.
    std::vector<double> sum(kDimension, 0.0);
    double count = 0;
    for (int i = 0; i < previous->count(); ++i)
    {
        const auto item = previous->at(i);
        if (std::string(item->marker()) != kMarker)
            continue; //< Pooled by something else: started over.

        double itemCount = 0;
        double norm = 0;
        if (std::sscanf(item->state(), "%lf %lf", &itemCount, &norm) != 2)
            continue;
        for (int j = 0; j < kDimension; ++j)
            sum[j] += item->vectorData()[j] * norm * itemCount;
        count += itemCount;
    }

    for (int i = 0; i < vectors->count(); ++i)
    {
        const float* const vector = vectors->at(i)->vectorData();
        for (int j = 0; j < kDimension; ++j)
            sum[j] += vector[j];
        ++count;
    }

    std::vector<float> mean(kDimension);
    double squaredNorm = 0;
    for (int j = 0; j < kDimension; ++j)
    {
        mean[j] = (float) (sum[j] / count);
        squaredNorm += (double) mean[j] * mean[j];
    }

    auto result = makePtr<List<IPooledVector>>();
    result->addItem(makePtr<PooledVector>(kMarker,
        std::move(mean),
        std::to_string(count) + " " + std::to_string(std::sqrt(squaredNorm))));
    *outResult = result.releasePtr();
}
```

It needs `<cmath>`, `<cstdio>`, `<string>` and `nx/sdk/vectorizer/helpers/track_vector.h`, where
`PooledVector` is declared. This is what the Server does when the module does not pool; a module
pools itself to do better, e.g. to weigh the frames by quality, or to keep several vectors.

---------------------------------------------------------------------------------------------------
## Vectorizing texts

`ITextVectorizer::evaluateEmbeddings()` gets UTF-8 texts - search queries as the user typed them.
Any preprocessing, such as tokenization or lowercasing, is the module's.

It returns `IEmbeddings`: `count()` vectors, one per text, contiguous in `data()`, of the same
format and model as the frame vectors - see [Frame vectors](#frame-vectors).
`IEmbeddings::scoreThreshold()` is the cosine similarity below which a Track does not match the
query, or a value <= -1 for no threshold - see [Similarity thresholds](#similarity-thresholds).

---------------------------------------------------------------------------------------------------
## Reference

### Installation

The Server loads a module from `plugins_vectorizer` next to its binary. If no module is found,
vectorization is disabled. Multiple modules are a configuration error and none is loaded.

Distributions install modules into the sibling `plugins_vectorizer_optional` directory, where they
are inactive. To activate a module, move it into `plugins_vectorizer` and restart the Server.
To switch modules, replace the active module and restart.

A module can be a library directly in `plugins_vectorizer` or in a same-named subdirectory with
its dependencies:

```
plugins_vectorizer/
    my_vectorizer/
        libmy_vectorizer.so     # my_vectorizer.dll on Windows
        libmy_inference.so
        model.bin
```

On Linux, use `$ORIGIN`-relative library search paths for bundled dependencies. On Windows, the
Server temporarily sets the module directory as the DLL directory during loading, unless
`disablePluginLinkedDllLookup` is enabled. Bundling dependencies does not by itself prevent symbol
conflicts; see [Deployment](#deployment).

### Object lifecycle

`createNxVectorizer()` returns an `IVectorizerModule`, or null on initialization failure. The
Server then:

1. Calls `obtainVisionVectorizer()` and `obtainTextVectorizer()`. A successful null result means
    the modality is unsupported. At least one modality is required; an error from either method
    rejects the module.
2. Validates the Vectorizers' model ids and dimensions before accepting requests.
3. On stopping, calls `IVectorizer::stop()`, waits for the calls still running, and releases its
    references to the Vectorizers and the module.

There is no separate start step. Models may be initialized in the entry point, in `obtain...()`,
or lazily in `evaluateRegions()` / `evaluateEmbeddings()`. Lazy initialization failures must be
reported as request errors.

### Threading

`evaluateRegions()`, `poolTrackVectors()` and `evaluateEmbeddings()` are synchronous; no callbacks
cross the SDK boundary. The Server may call them concurrently, and modules must serialize access
internally if their backend requires it.

`modelId()`, `dimension()` and `imageScoreThreshold()` may be called at any time, also while
inference runs in another thread; they return constants, and must be safe to call concurrently.
The module's `obtain...()` methods are called sequentially during loading, before inference starts.

The Server waits for the running calls on stopping. `IVectorizer::stop()` is called first: a module
which can interrupt inference - between its internal batches, or by cancelling a request it made
itself - returns from the running calls as soon as it can, with an error where a result is no
longer possible. The default does nothing, and the calls finish on their own. Configure any
supported inference timeouts inside the module.

### Argument and result lifetime

- The input (`IList<IFrameRegions>`, `IList<ITrackVector>` or `IStringList`) and its items belong
    to the Server and must not be used after returning, unless the module calls `addRef()` on
    them. This includes each `IFrameRegions`' own frame and region list.
- The returned `IEmbeddings`, `IImageEmbeddings` or `IList<IPooledVector>` is handed over to the
    Server: the module gives up one reference to it and the Server releases it when it is done. A
    module which keeps a pointer to the returned object - a cached or reused instance - must call
    `addRef()` on it before returning it.
- A failure is reported through the returned `Result`, and the result then carries no embeddings.
    The reference to the error message is handed over to the Server and released in the same way
    as a successful result object.
- The same rule applies to a Vectorizer returned by `obtainVisionVectorizer()` /
    `obtainTextVectorizer()`: the module gives up one reference to it, and the Server releases that
    reference when it no longer needs the Vectorizer. A module which returns an already existing
    instance must call `addRef()` on it before returning it.

### Similarity thresholds

`IEmbeddings::scoreThreshold()` is the minimum cosine similarity for a text-query match. The module
reports this model-specific threshold; a value <= -1 disables it. Image results
(`IImageEmbeddings`) do not carry a threshold.

`IVisionVectorizer::imageScoreThreshold()` is the minimum cosine similarity for an image-to-image
match - in a search for the Tracks similar to a given one. It is separate from the text one, since
images are much closer to each other than to texts. A value <= -1, as by default, leaves it to the
Server settings, which apply also when there is no module.

### Batching

Input lists are non-null and non-empty, and so are their items; a Vision Vectorizer's frames each
carry a non-null, non-empty region list of non-null regions in turn. The module splits requests
into backend-sized batches; it must not reject a request solely because it exceeds the backend's
batch size.

Whatever the internal batching, the result must contain exactly one result per requested input, in
the same order. A Text Vectorizer returns one vector per text. A Vision Vectorizer returns one
result per frame: either a vector for every region of the frame, in the order of its regions and
carrying the region's track id, or an error for the frame as a whole - never a mix of the two. So
a frame which cannot be processed does not discard the vectors produced for the other frames of
the request. A frame error contains both an `ErrorCode` and a non-empty message, and the Server
does not send that frame again. An error in the outer `Result` is reserved for a failure of the
request as a whole, such as an unavailable model or accelerator; the Server does not send the
frames of that request again either, as it does not those of a request the module takes too long
to answer. A module which cannot take a request now, but will later - its model is still loading,
its accelerator is taken - answers with `ErrorCode::inProgress` instead: the Server keeps the
frames and sends them again on a later pass of its cycle.

### Model id

`IVectorizer::modelId()` identifies the vector space. Vectors with different ids are not compared.

- The id is non-null, non-empty and constant for the lifetime of the Vectorizer object.
- Change the id when model, weight or preprocessing changes make vectors no longer comparable.
    Preserve it across backend or precision changes if the vectors remain comparable.
- `dimension()` is positive and constant for a given model id.
- If both Vision and Text Vectorizers are provided, their model ids and dimensions must match;
    otherwise the Server rejects the module.

### Configuration

A module uses its own `.ini` file; see `nx/kit/ini_config.h`. Configuration does not cross the SDK
interface, and modules must not depend on Server configuration internals.

### Errors

`obtain...()`, `evaluateRegions()`, `poolTrackVectors()` and `evaluateEmbeddings()` report failures
through `Result` with an `nx::sdk::ErrorCode` and an error message. Exceptions must never cross the
module boundary, including the entry point and getters: the exception ABI may differ between the
module and Server.

Request errors do not disable the Vectorizer, except for `ErrorCode::notImplemented` in the outer
`Result`: the Server proxy then rejects new requests for that modality. Already accepted requests
may still reach the module. A known unsupported modality should instead return a successful null
result from `obtain...()`.

`ErrorCode::inProgress` in the outer `Result` of `evaluateRegions()` defers the request: the frames
stay in the queue of the Server, which goes on with them on a later pass - see Batching.

### Deployment

The module runs inside the Server process. Follow @ref md_src_nx_sdk_dynamic_libraries for linking
and dependency rules, including the platform-specific runtime exceptions. Avoid re-exporting
symbols from static dependencies (`-Wl,--exclude-libs,ALL` on ELF platforms).

Out-of-process inference requires a proxy module loaded into the Server. The proxy implements this
SDK contract and communicates with the inference service, as the service-proxy Vectorizer does;
moving inference out of process is not a loader setting.

Model files are supplied and managed by the module, not through the SDK interface.
