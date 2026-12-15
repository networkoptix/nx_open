// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

/**@file
 * Entry point of a Vectorizer module.
 *
 * ATTENTION: If the module is linked to any dynamic libraries, including the ones from the OS,
 * consult @ref md_src_nx_sdk_dynamic_libraries to avoid potential issues - a Vectorizer module
 * typically depends on heavy inference libraries, which makes those issues likely.
 */

#include <nx/sdk/vectorizer/i_vectorizer_module.h>

namespace nx::sdk::vectorizer {

/**
 * Prototype of the entry point function of a Vectorizer module.
 *
 * The Server calls it once, right after loading the library, and destroys the returned object (via
 * releaseRef()) when it stops using the module. Returning null means the module cannot work at all
 * in the current environment.
 *
 * The function must not throw.
 */
extern "C" typedef IVectorizerModule* createNxVectorizer();
struct VectorizerEntryPoint
{
    static constexpr char kFuncName[] = "createNxVectorizer";
    using Func = createNxVectorizer*;
};

} // namespace nx::sdk::vectorizer
