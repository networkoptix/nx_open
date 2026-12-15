// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/i_list.h>
#include <nx/sdk/interface.h>
#include <nx/sdk/result.h>

#include "i_frame_regions.h"
#include "i_image_embeddings.h"
#include "i_track_vector.h"
#include "i_vectorizer.h"

namespace nx::sdk::vectorizer {

/**
 * Produces embedding vectors for marked regions of video frames - typically Object Track Best
 * Shots, which the Server then stores to enable the similarity search.
 */
class IVisionVectorizer: public Interface<IVisionVectorizer, IVectorizer>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IVisionVectorizer"); }

    /** Called by evaluateRegions() */
protected:
    virtual void doEvaluateRegions(
        Result<const IImageEmbeddings*>* outResult, const IList<IFrameRegions>* frames) = 0;

    /**
     * Vectorizes the marked regions of the given frames, blocking until it is done. Can be
     * called concurrently from several threads.
     *
     * The Server sends the whole frame, not a crop: the module decides the crop, margin and any
     * other context around a region itself, and may use different internal processing for
     * different IVectorizationRegion::objectType() values while still producing vectors for a
     * single model.
     *
     * @param frames Frames to vectorize regions of; never null, never empty. Any count of frames
     *     or of regions per frame is valid: a module with a batch size of its own splits them
     *     internally. Neither this list nor its items should be used after returning from this
     *     method, unless the module calls addRef() on them.
     * @return One result per frame, in the order of the frames: either a vector for every
     *     region of the frame, or an error for the frame as a whole. An error of the outer Result
     *     means that the request as a whole could not be processed. The reference to the returned
     *     object is transferred to the Server, which releases it when done; a module which keeps
     *     a pointer to the returned object - e.g. a cached or reused instance - must call
     *     addRef() on it before returning it.
     *
     * An error fails this request only, and the Server goes on to the next one - except for
     * ErrorCode::notImplemented, which reports that this Vectorizer does not exist after all and
     * makes the Server stop calling it until the next restart, and ErrorCode::inProgress, which
     * reports that the module cannot take the request now, e.g. while its model is loading: the
     * Server keeps the frames and sends them again later.
     */
public:
    Result<const IImageEmbeddings*> evaluateRegions(const IList<IFrameRegions>* frames)
    {
        Result<const IImageEmbeddings*> result;
        doEvaluateRegions(&result, frames);
        return result;
    }

    /** Called by poolTrackVectors() */
protected:
    virtual void doPoolTrackVectors(Result<const IList<IPooledVector>*>* outResult,
        const Uuid* trackId,
        const IList<IPooledVector>* previous,
        const IList<ITrackVector>* vectors)
    {
        (void) trackId;
        (void) previous;
        (void) vectors;
        *outResult = Error(ErrorCode::notImplemented, nullptr);
    }
    /**
     * Adds the vectors produced for some more frames of an Object Track to the ones representing
     * the Track in the search - their count and the way to obtain them is the module's choice,
     * e.g. a single average, or the min, max and average. The result replaces `previous`. Can be
     * called concurrently with evaluateRegions().
     *
     * Implementing it is optional: if it returns ErrorCode::notImplemented, as the default does,
     * the Server represents the Track by the L2-normalized average of its vectors.
     *
     * @param previous What this method returned for the Track the last time, in the same order,
     *     with the same states; empty for a Track not pooled yet. Never null.
     * @param vectors The vectors of the frames not pooled yet. Never null, never empty.
     * @return At least one vector. The reference to the returned list is transferred to the
     *     Server.
     */
public:
    Result<const IList<IPooledVector>*> poolTrackVectors(
        Uuid trackId, const IList<IPooledVector>* previous, const IList<ITrackVector>* vectors)
    {
        Result<const IList<IPooledVector>*> result;
        doPoolTrackVectors(&result, &trackId, previous, vectors);
        return result;
    }

    /**
     * The minimum cosine similarity of the vector of an image to that of another one for a match
     * in a search for the Object Tracks similar to a given one. Unlike the threshold of a text
     * query - see IEmbeddings::scoreThreshold() - it compares images to images, which are much
     * closer to each other than images to texts.
     *
     * @return The threshold, or any value not greater than -1, as the default returns, to leave it
     *     to the Server settings.
     */
    virtual float imageScoreThreshold() const { return -1.0F; }
};
using IVisionVectorizer0 = IVisionVectorizer;

} // namespace nx::sdk::vectorizer
