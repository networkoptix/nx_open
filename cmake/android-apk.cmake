## Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

option(buildApk
    "Build Android APK automatically. Uncheck if you want to use Qt Creator to debug the application."
    ON)

option(androidDebuggable
    "Make APK and AAB debuggable in release builds (for automated tests, not for publishing)."
    OFF)

if(androidDebuggable)
    message(STATUS "Android packages are debuggable (androidDebuggable is ON)")
endif()

function(find_buildtools sdk_path result_variable)
    set(buildToolsDir "${sdk_path}/build-tools")

    file(GLOB versions RELATIVE "${buildToolsDir}" CONFIGURE_DEPENDS "${buildToolsDir}/*.*.*")
    list(SORT versions)

    if(NOT versions)
        message(FATAL_ERROR "Android Build Tools are not found in ${buildToolsDir}.")
    endif()

    list(GET versions -1 version)
    set(${result_variable} "${version}" PARENT_SCOPE)
endfunction()

function(add_android_apk target)
    set(options)
    set(oneValueArgs TARGET FILE_NAME QML_ROOT_PATH VERSION TEMPLATE
        MIN_SDK_VERSION TARGET_SDK_VERSION GRADLE_DEPENDENCIES DEPENDS)
    set(multiValueArgs QML_IMPORT_PATHS EXTRA_LIBS EXTRA_JAVA_LIBS)

    cmake_parse_arguments(APK "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT TARGET ${APK_TARGET})
        message(FATAL_ERROR "Target ${APK_TARGET} does not exist.")
    endif()

    string(REPLACE ";" "," extra_libs "${APK_EXTRA_LIBS}")

    find_buildtools("$ENV{ANDROID_HOME}" buildtools_version)

    if(APK_QML_IMPORT_PATHS)
        set(qml_import_paths "    \"qml-import-paths\": \"${APK_QML_IMPORT_PATHS}\",\n")
    else()
        set(qml_import_paths)
    endif()

    set(PACKAGE_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/${target}_apk_template)
    # This directory is used after the build by the AAB packaging script.
    nx_store_ignored_build_directory(${PACKAGE_SOURCE})

    if(NOT ANDROID_HOST_TAG)
        set(ANDROID_HOST_TAG ${CMAKE_ANDROID_NDK_TOOLCHAIN_HOST_TAG})
    endif()

    if(NOT APK_MIN_SDK_VERSION)
        set(APK_MIN_SDK_VERSION 26)
    endif()
    if(NOT APK_TARGET_SDK_VERSION)
        set(APK_TARGET_SDK_VERSION 36)
    endif()

    if(CMAKE_HOST_WIN32)
        set(host_executable_suffix ".exe")
    else()
        set(host_executable_suffix "")
    endif()

    set(settings
        "{\n"
        "    \"description\": \"This file is generated and should not be modified by hand.\",\n"
        "    \"qt\": \"${QT_DIR}\",\n"
        "    \"sdk\": \"$ENV{ANDROID_HOME}\",\n"
        "    \"sdkBuildToolsRevision\": \"${buildtools_version}\",\n"
        "    \"android-min-sdk-version\": \"${APK_MIN_SDK_VERSION}\",\n"
        "    \"android-target-sdk-version\": \"${APK_TARGET_SDK_VERSION}\",\n"
        "    \"ndk\": \"${CMAKE_ANDROID_NDK}\",\n"
        "    \"toolchain-prefix\": \"llvm\",\n"
        "    \"tool-prefix\": \"llvm\",\n"
        "    \"useLLVM\": true,\n"
        "    \"toolchain-version\": \"${CMAKE_ANDROID_NDK_TOOLCHAIN_VERSION}\",\n"
        "    \"ndk-host\": \"${ANDROID_HOST_TAG}\",\n"
        "    \"architectures\": {\"${CMAKE_ANDROID_ARCH_ABI}\": \"${CMAKE_LIBRARY_ARCHITECTURE}\"},\n"
        "    \"android-package-source-directory\": \"${PACKAGE_SOURCE}\",\n"
        # Must match android:extractNativeLibs="true" in the manifest: Gradle rejects the APK if
        # legacy packaging is off (Qt honors this setting since 6.11.3, QTBUG-146124).
        "    \"android-legacy-packaging\": true,\n"
        "    \"android-extra-libs\": \"${extra_libs}\",\n"
        "    \"stdcpp-path\": \"${CMAKE_ANDROID_NDK}/toolchains/llvm/prebuilt/${ANDROID_HOST_TAG}/sysroot/usr/lib\",\n"
        "    \"qml-root-path\": \"${APK_QML_ROOT_PATH}\",\n"
        ${qml_import_paths}
        "    \"qml-importscanner-binary\": \"${QT_HOST_PATH}/${QT6_HOST_INFO_LIBEXECDIR}/qmlimportscanner${host_executable_suffix}\",\n"
        "    \"rcc-binary\": \"${QT_HOST_PATH}/${QT6_HOST_INFO_LIBEXECDIR}/rcc${host_executable_suffix}\",\n"
        "    \"application-binary\": \"${APK_TARGET}\"\n"
        "}\n"
    )

    string(CONCAT settings ${settings})

    set(settings_file "${CMAKE_CURRENT_BINARY_DIR}/android-deployment-settings.json")
    file(GENERATE OUTPUT "${settings_file}" CONTENT "${settings}")
    nx_store_known_file(${settings_file})

    if(CMAKE_BUILD_TYPE MATCHES "Release|RelWithDebInfo" AND NOT developerBuild)
        set(build_type "release")
        set(build_type_arg "--release")
        set(apk_suffix "release-unsigned")
    else()
        set(build_type "debug")
        set(build_type_arg)
        set(apk_suffix "debug")
    endif()

    set(apk_dir "${CMAKE_CURRENT_BINARY_DIR}/${APK_TARGET}_apk")
    set(libs_dir "${apk_dir}/libs")

    string(REPLACE ";" "\n" java_libs "${APK_EXTRA_JAVA_LIBS}\n")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/extra_java_libs.txt "${java_libs}")
    nx_store_known_file(${CMAKE_CURRENT_BINARY_DIR}/extra_java_libs.txt)

    file(READ ${QT_DIR}/src/android/templates/build.gradle FILE_CONTENTS)

    if(APK_GRADLE_DEPENDENCIES)
        string(REGEX REPLACE
            "(\ndependencies {\n)"
            "\\1${APK_GRADLE_DEPENDENCIES}\n"
            FILE_CONTENTS "${FILE_CONTENTS}")
    endif()

    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(DO_NOT_STRIP
            "androidComponents {\n
                onVariants(selector().withBuildType(\"debug\")) {\n
                    packaging.jniLibs.keepDebugSymbols.add(\"**/*.so\")\n
                }\n
            }\n")

        string(REGEX REPLACE
            "(\ndependencies {\n)"
            "${DO_NOT_STRIP}\\1\n"
            FILE_CONTENTS "${FILE_CONTENTS}")
    endif()

    # Appended after the template's android block, so it takes precedence over it. Debug builds
    # are debuggable anyway.
    if(androidDebuggable)
        string(APPEND FILE_CONTENTS
            "\nandroid {\n"
            "    buildTypes {\n"
            "        release {\n"
            "            debuggable = true\n"
            "        }\n"
            "    }\n"
            "}\n")
    endif()

    # Unlike file(WRITE), keeps the timestamp if the content is unchanged, so the APK is rebuilt
    # only when the Gradle script actually changes.
    set(gradle_file ${CMAKE_CURRENT_BINARY_DIR}/build.gradle)
    file(GENERATE OUTPUT ${gradle_file} CONTENT "${FILE_CONTENTS}")
    nx_store_known_file(${gradle_file})

    if("hwaddress" IN_LIST enabledSanitizers)
        set(wrapsh_path "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/wrap.sh")
        set(copy_wrapsh_command
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${wrapsh_path} ${apk_dir}/resources/lib/${CMAKE_ANDROID_ARCH_ABI}/wrap.sh)
    else()
        set(copy_wrapsh_command)
    endif()

    set(copy_crashpad_handler_command
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CRASHPAD_HANDLER_PATH} ${apk_dir}/resources/lib/${CMAKE_ANDROID_ARCH_ABI})

    if(APK_EXTRA_JAVA_LIBS)
        set(copy_java_libs_command COMMAND ${CMAKE_COMMAND} -E copy ${APK_EXTRA_JAVA_LIBS} ${libs_dir})
    else()
        set(copy_java_libs_command)
    endif()

    set(apk_unsigned_file_name ${CMAKE_CURRENT_BINARY_DIR}/${APK_TARGET}_apk-${apk_suffix}.apk)

    add_custom_command(
        COMMENT "Generating ${apk_unsigned_file_name}"
        OUTPUT ${apk_unsigned_file_name}
        DEPENDS ${APK_TARGET} ${APK_DEPENDS} ${gradle_file}
        COMMAND ${CMAKE_COMMAND} -E remove_directory ${PACKAGE_SOURCE} ${apk_dir}
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${APK_TEMPLATE} ${PACKAGE_SOURCE}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${gradle_file} ${PACKAGE_SOURCE}/build.gradle
        COMMAND ${CMAKE_COMMAND} -E make_directory "${libs_dir}/${CMAKE_ANDROID_ARCH_ABI}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${apk_dir}/resources/lib/${CMAKE_ANDROID_ARCH_ABI}"
        ${copy_java_libs_command}
        ${copy_wrapsh_command}
        ${copy_crashpad_handler_command}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${APK_TARGET}>"
            "${apk_dir}/libs/${CMAKE_ANDROID_ARCH_ABI}/lib${APK_TARGET}_${CMAKE_ANDROID_ARCH_ABI}.so"
        COMMAND ${CMAKE_COMMAND} -E env
            JAVA_HOME=${CONAN_OPENJDK_ROOT}
            --modify PATH=path_list_prepend:${CONAN_OPENJDK_ROOT}/bin
            $<TARGET_FILE:Qt6::androiddeployqt> ${build_type_arg}
            --input ${settings_file} --output ${apk_dir} --gradle --verbose
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${apk_dir}/build/outputs/apk/${build_type}/${APK_TARGET}_apk-${apk_suffix}.apk"
            ${apk_unsigned_file_name}
        COMMAND ${CMAKE_COMMAND} -E remove_directory ${apk_dir}
    )
    # The contents of PACKAGE_SOURCE will be used by AAB build build script. We need to keep it.

    set(target_args)
    if(buildApk)
        set(target_args ALL)
    endif()

    add_custom_target(${target}-unsigned ${target_args} DEPENDS ${apk_unsigned_file_name})
    if(codeSigning)
        include(android_signing)

        set(sign_apk_command)
        nx_get_android_sign_command(sign_apk_command ${apk_unsigned_file_name} ${APK_FILE_NAME})
        add_custom_command(
            COMMENT "Signing ${APK_FILE_NAME}"
            DEPENDS ${apk_unsigned_file_name}
            ${sign_apk_command}
            OUTPUT ${APK_FILE_NAME}
            VERBATIM
        )
    else()
        add_custom_command(
            COMMENT "Copying ${APK_FILE_NAME}"
            DEPENDS ${apk_unsigned_file_name}
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${apk_unsigned_file_name} ${APK_FILE_NAME}
            OUTPUT ${APK_FILE_NAME}
            VERBATIM
        )
    endif()
    add_custom_target(${target} ${target_args} DEPENDS ${APK_FILE_NAME})

    string(REPLACE ";" " " extra_libs "${APK_EXTRA_LIBS}")

    set(pro_file_content
        "#This file is generated and should not be modified by hand.\n"
        "TEMPLATE = app\n"
        "TARGET = ${APK_TARGET}\n"
        "VERSION = ${APK_VERSION}\n"
        "CONFIG(debug, debug|release): CONFIG += qml_debug\n"
        "QML_IMPORT_PATH = ${APK_QML_IMPORT_PATHS}\n"
        "QML_ROOT_PATH = ${APK_QML_ROOT_PATH}\n"
        "ANDROID_EXTRA_LIBS += ${extra_libs}\n"
        "DESTDIR = $<TARGET_FILE_DIR:${APK_TARGET}>\n"
        "ANDROID_PACKAGE_SOURCE_DIR = $$_PRO_FILE_PWD_/android\n"
        "OTHER_FILES += $$ANDROID_PACKAGE_SOURCE_DIR/AndroidManifest.xml\n"
    )
    string(CONCAT pro_file_content ${pro_file_content})

    set(pro_file "${CMAKE_CURRENT_BINARY_DIR}/${APK_TARGET}.pro")
    file(GENERATE OUTPUT "${pro_file}" CONTENT "${pro_file_content}")
    nx_store_known_file(${pro_file})
endfunction()
