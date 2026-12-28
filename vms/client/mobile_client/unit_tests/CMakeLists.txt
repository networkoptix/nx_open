## Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

nx_add_test(mobile_client_ut
    PUBLIC_LIBS
        nx_vms_common_test_support
        mobile_client_library
    PRIVATE_LIBS
        # The model of QML TreeView, see tree_view_model_adapter_ut.cpp.
        Qt6::QmlModelsPrivate
    PROJECT VMS
    SUITES
    COMPONENT Client
    FOLDER client/tests
    ADDITIONAL_MOCABLES
        src/nx/vms/client/mobile/ui/fake_result_screen.h
)

add_subdirectory(qml)
