## Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

nx_add_test(nx_vms_client_core_ut
    PUBLIC_LIBS
        nx_vms_client_core
        nx_vms_common_test_support
        Qt6::Test
    PROJECT VMS
    COMPONENT Client
    SUITES
    FOLDER client/tests
    FORCE_INCLUDE
        ${nx_utils_dir}/src/nx/utils/test_support/custom_gtest_printers.h
    ADDITIONAL_MOCABLES
        src/nx/vms/client/core/jsapi/globals_ut.cpp
        src/nx/vms/client/core/qml/enums_as_singletons_ut.cpp
        src/nx/vms/client/core/system_finder/mock_cloud_status_watcher.h
        src/nx/vms/client/core/system_finder/mock_module_discovery_manager.h
)
