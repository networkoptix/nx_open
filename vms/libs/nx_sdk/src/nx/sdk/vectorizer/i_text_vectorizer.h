// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/i_string_list.h>
#include <nx/sdk/interface.h>
#include <nx/sdk/result.h>

#include "i_embeddings.h"
#include "i_vectorizer.h"

namespace nx::sdk::vectorizer {

/**
 * Produces embedding vectors for texts - typically user search queries, which the Server uses as
 * a reference vector when searching among the stored image vectors. Thus, a Text Vectorizer is
 * useful only together with a Vision Vectorizer having the same modelId().
 */
class ITextVectorizer: public Interface<ITextVectorizer, IVectorizer>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::ITextVectorizer"); }

    /** Called by evaluateEmbeddings() */
protected:
    virtual void doEvaluateEmbeddings(
        Result<const IEmbeddings*>* outResult, const IStringList* texts) = 0;

    /**
     * Vectorizes the given texts. Can be called concurrently from several threads.
     *
     * @param texts Texts to vectorize, in UTF-8; never null, never empty. Any count is valid: a
     * module with a batch size of its own splits them internally. This object should not be used
     * after returning from this method, unless the module calls addRef() on it.
     * @return One vector per input, in the order of the inputs, or an error. The reference to the
     *     returned object is transferred to the Server, which releases it when done; a module
     *     which keeps a pointer to the returned object - e.g. a cached or reused instance - must
     *     call addRef() on it before returning it.
     *
     * An error fails this request only, and the Server goes on to the next one - except for
     * ErrorCode::notImplemented, which reports that this Vectorizer does not exist after all and
     * makes the Server stop calling it until the next restart.
     */
public:
    Result<const IEmbeddings*> evaluateEmbeddings(const IStringList* texts)
    {
        Result<const IEmbeddings*> result;
        doEvaluateEmbeddings(&result, texts);
        return result;
    }
};
using ITextVectorizer0 = ITextVectorizer;

} // namespace nx::sdk::vectorizer
