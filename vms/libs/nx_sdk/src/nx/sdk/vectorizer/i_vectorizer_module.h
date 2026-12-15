// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/interface.h>
#include <nx/sdk/result.h>

#include "i_text_vectorizer.h"
#include "i_vision_vectorizer.h"

namespace nx::sdk::vectorizer {

/**
 * The root object of a Vectorizer module - a dynamic library which the Server looks up and loads
 * if it is present, and which converts images and search queries into embedding vectors.
 *
 * The object is created by the entry point function declared in nx/sdk/vectorizer/entry_point.h.
 *
 * Providing both a Vision and a Text Vectorizer is what makes the search by a text query
 * possible.
 *
 * See @ref md_src_nx_sdk_vectorizer_contract.
 */
class IVectorizerModule: public Interface<IVectorizerModule>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IVectorizerModule"); }

    /** Called by obtainVisionVectorizer() */
protected:
    virtual void doObtainVisionVectorizer(Result<IVisionVectorizer*>* outResult) = 0;
    /**
     * Provides the module's Vision Vectorizer, either creating it or returning an already
     * existing instance.
     *
     * @return Pointer to an object that implements the IVisionVectorizer interface, or null if
     *     this module does not vectorize images - which is not treated as an error. An error means
     *     the module meant to provide one but could not (e.g. failed to load).
     */
public:
    Result<IVisionVectorizer*> obtainVisionVectorizer()
    {
        Result<IVisionVectorizer*> result;
        doObtainVisionVectorizer(&result);
        return result;
    }

    /** Called by obtainTextVectorizer() */
protected:
    virtual void doObtainTextVectorizer(Result<ITextVectorizer*>* outResult) = 0;
    /**
     * Provides the module's Text Vectorizer, either creating it or returning an already existing
     * instance.
     *
     * If this module also provides a Vision Vectorizer, both must report the same
     * IVectorizer::modelId(), because the Server searches the vectors produced by one of them
     * using a reference vector produced by the other.
     *
     * @return Pointer to an object that implements the ITextVectorizer interface, or null if this
     *     module does not vectorize texts - which is not treated as an error. An error means the
     *     module meant to provide one but could not.
     */
public:
    Result<ITextVectorizer*> obtainTextVectorizer()
    {
        Result<ITextVectorizer*> result;
        doObtainTextVectorizer(&result);
        return result;
    }
};
using IVectorizerModule0 = IVectorizerModule;

} // namespace nx::sdk::vectorizer
