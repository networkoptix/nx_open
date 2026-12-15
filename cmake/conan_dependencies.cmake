## Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

include(${CMAKE_CURRENT_LIST_DIR}/conan_utils.cmake)

set(_additional_conan_parameters)

# Get dependencies.
set(conan_profile ${targetDevice})
if(targetDevice MATCHES "^windows")
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(conan_profile "${targetDevice}_debug")
    else()
        set(conan_profile "${targetDevice}_release")
    endif()
endif()

set(use_clang ${useClang})
nx_to_python_compatible_bool(use_clang)
list(APPEND _additional_conan_parameters "-o useClang=${use_clang}")

set(with_clang_format ${withClangFormat})
nx_to_python_compatible_bool(with_clang_format)
list(APPEND _additional_conan_parameters "-o withClangFormat=${with_clang_format}")

list(APPEND _additional_conan_parameters "-o targetDevice=${targetDevice}")

# With a single-config generator, CMakeDeps files are needed only for the CMake build type.
get_property(is_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT is_multi_config AND CMAKE_BUILD_TYPE)
    list(APPEND _additional_conan_parameters "-o cmakeBuildType=${CMAKE_BUILD_TYPE}")
endif()

if(NOT developerBuild)
    list(APPEND _additional_conan_parameters "-o installRuntimeDependencies=False")
endif()

# withAnalyticsServer enabled by default on some platforms, but it will be defined after this code (and the order
# can't be changed easily). So we can't just use withAnalyticsServer option here.
if(DEFINED withAnalyticsServer AND NOT withAnalyticsServer)
    list(APPEND _additional_conan_parameters "-o withAnalyticsServer=False")
endif()

if(DEFINED withAnalyticsVectorization AND NOT withAnalyticsVectorization)
    list(APPEND _additional_conan_parameters "-o withAnalyticsVectorization=False")
endif()

if(withTorchVectorizerPlugin)
    list(APPEND _additional_conan_parameters "-o withTorchVectorizerPlugin=True")
endif()

if(withTensorRtVectorizerBackend)
    list(APPEND _additional_conan_parameters "-o withTensorRtVectorizerBackend=True")
endif()

if(withVectorizerServiceProxyPlugin)
    list(APPEND _additional_conan_parameters "-o withVectorizerServiceProxyPlugin=True")
endif()

string(JOIN "," _flavors ${distribution_flavor_list})
if(NOT openSourceBuild)
    list(APPEND _additional_conan_parameters "-o flavors=${_flavors}")
endif()

if(targetDevice MATCHES "windows")
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(build_type "Debug")
    else()
        set(build_type "RelWithDebInfo")
    endif()
elseif(targetDevice MATCHES "^ios|^android")
    set(build_type "RelWithDebInfo")
else()
    set(build_type "Release")
endif()

if(customization)
    list(APPEND _additional_conan_parameters "-o customization=${customization}")
endif()

if(targetDevice MATCHES "^linux|^edge")
    list(APPEND _additional_conan_parameters
        "--profile:host ${open_source_root}/cmake/conan_profiles/gcc.profile")
elseif(targetDevice MATCHES "^macos|^ios")
    list(APPEND _additional_conan_parameters
        "--profile:host ${open_source_root}/cmake/conan_profiles/xcode.profile")
endif()

set(conan_build_profile)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND _additional_conan_parameters
        "--profile:build ${open_source_root}/conan_profiles/build/linux.profile")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
    list(APPEND _additional_conan_parameters
        "--profile:build ${open_source_root}/conan_profiles/build/windows.profile")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    list(APPEND _additional_conan_parameters
        "--profile:build ${open_source_root}/conan_profiles/build/macos.profile")
endif()

nx_run_conan(
    BUILD_TYPE ${build_type}
    PROFILE ${CMAKE_SOURCE_DIR}/conan_profiles/${conan_profile}.profile
    FLAGS ${_additional_conan_parameters}
)

set(CONAN_DISABLE_CHECK_COMPILER ON)

include(${CMAKE_BINARY_DIR}/conan_paths.cmake)

# CMakeDeps generates *-config.cmake files in the output folder. CMake needs CMAKE_PREFIX_PATH
# to find them in config mode.
list(PREPEND CMAKE_PREFIX_PATH ${CMAKE_BINARY_DIR})

nx_check_package_paths_changes(conan ${CONAN_DEPENDENCIES})

# Load dependencies.
if(CONAN_GCC-TOOLCHAIN_ROOT)
    set(CONAN_COMPILER gcc)
    set(ENV{TOOLCHAIN_DIR} ${CONAN_GCC-TOOLCHAIN_ROOT})
endif()

if(CONAN_CLANG_ROOT AND NOT DEFINED ENV{CLANG_DIR})
    set(ENV{CLANG_DIR} ${CONAN_CLANG_ROOT})
endif()

if(CONAN_ANDROID-SDK_ROOT)
    set(ENV{ANDROID_HOME} ${CONAN_ANDROID-SDK_ROOT})
endif()

if(CONAN_ANDROID-NDK_ROOT)
    set(ENV{ANDROID_NDK} ${CONAN_ANDROID-NDK_ROOT})
endif()

if(CONAN_QT_ROOT)
    set(QT_DIR ${CONAN_QT_ROOT})
endif()

if(CONAN_MSVC-REDIST_ROOT)
    set(vcrt_directory ${CONAN_MSVC-REDIST_ROOT})
endif()

if(CONAN_DIRECTX_ROOT)
    include(${CONAN_DIRECTX_ROOT}/directx.cmake)
endif()

if(CONAN_WINSDK-REDIST_ROOT)
    set(ucrt_directory ${CONAN_WINSDK-REDIST_ROOT})
endif()

if(CONAN_CUDA-TOOLKIT_ROOT)
    set(CUDAToolkit_ROOT ${CONAN_CUDA-TOOLKIT_ROOT})
    set(ENV{CUDA_PATH} ${CONAN_CUDA-TOOLKIT_ROOT})
endif()

if(CONAN_VMS_HELP_ROOT)
    set(help_directory ${CONAN_VMS_HELP_ROOT})
endif()

if(CONAN_MOBILE_USER_MANUAL_ROOT)
    set(mobile_help_directory ${CONAN_MOBILE_USER_MANUAL_ROOT})
endif()

if(CONAN_QUICK_START_GUIDE_ROOT)
    set(quick_start_guide_directory ${CONAN_QUICK_START_GUIDE_ROOT})
endif()

# Exclude conan-generated env scripts from ninja_clean (some, e.g. os_deps_env.sh, are sourced
# only transitively by conanbuild.sh and named in no build.ninja rule).
file(GLOB _conan_env_scripts
    ${CMAKE_BINARY_DIR}/conanbuild.* ${CMAKE_BINARY_DIR}/conanrun.*
    ${CMAKE_BINARY_DIR}/conanbuildenv-* ${CMAKE_BINARY_DIR}/conanrunenv-*
    ${CMAKE_BINARY_DIR}/deactivate_conan* ${CMAKE_BINARY_DIR}/*env.sh)
foreach(_script ${_conan_env_scripts})
    nx_store_known_file(${_script})
endforeach()

nx_store_known_file(${CMAKE_BINARY_DIR}/lib/ffmpeg)
