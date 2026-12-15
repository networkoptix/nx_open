// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/sdk/interface.h>

namespace nx::sdk::vectorizer {

/**
 * The part common to IVisionVectorizer and ITextVectorizer.
 *
 * Vectorization is synchronous: evaluateEmbeddings() of the derived interfaces computes and
 * returns.
 *
 * The Server may call evaluateEmbeddings() concurrently from several threads, to keep an
 * accelerator busy. A module which cannot vectorize concurrently has to serialize the calls
 * internally. modelId() and dimension() may be called at any time, also while vectorization runs.
 *
 * How many inputs a single call carries is the Server's business, and how they are batched for
 * the accelerator is the module's: a call accepts any number of inputs, and a module which has a
 * batch size of its own splits them internally. A large request is therefore never a reason to
 * fail - only a reason to take longer.
 */
class IVectorizer: public Interface<IVectorizer>
{
public:
    static auto interfaceId() { return makeId("nx::sdk::vectorizer::IVectorizer"); }

    /**
     * Vectors are comparable only within a single model id: the Server stores them separately per
     * id, and searches image vectors using a text query vector produced for the same id.
     *
     * @return Stable id of the model, e.g. "siglip2-so400m-patch16-384". Never null, never empty.
     *     The value must not change during the lifetime of this object.
     */
    virtual const char* modelId() const = 0;

    /**
     * @return Number of components in each produced vector. Always positive. The value must not
     *     change during the lifetime of this object.
     */
    virtual int dimension() const = 0;

    /**
     * Tells the Vectorizer that no further results are wanted: the Server calls it once, before
     * releasing this object, and then waits for the calls which are still running.
     *
     * This is the only way to end a running evaluateEmbeddings() call early: a module which can
     * interrupt what it is doing - between its internal batches, by cancelling a request it made
     * itself - returns from those calls as soon as it can, with an error where a result is no
     * longer possible.
     *
     * Implementing it is optional: the default does nothing, which leaves the running calls to
     * finish on their own and the Server to wait for them.
     *
     * This method must not block waiting for the running calls, and must not throw.
     */
    virtual void stop() {}
};
using IVectorizer0 = IVectorizer;

} // namespace nx::sdk::vectorizer
