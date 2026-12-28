// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "mobile_client_meta_types.h"

#include <mutex>

#include <QtQml/QtQml>

#include <client_core/client_core_meta_types.h>
#include <mobile_client/mobile_client_settings.h>
#include <mobile_client/mobile_client_ui_controller.h>
#include <models/camera_list_model.h>
#include <models/layouts_model.h>
#include <nx/client/mobile/motion/chunk_position_watcher.h>
#include <nx/client/mobile/two_way_audio/voice_spectrum_item.h>
#include <nx/mobile_client/controllers/audio_controller.h>
#include <nx/mobile_client/controllers/resource_ptz_controller.h>
#include <nx/mobile_client/models/ptz_preset_model.h>
#include <nx/vms/client/core/animation/kinetic_animation.h>
#include <nx/vms/client/core/common/utils/cloud_url_helper.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/core/watchers/user_watcher.h>
#include <nx/vms/client/core/watchers/watermark_watcher.h>
#include <nx/vms/client/mobile/camera/buttons/camera_button_controller.h>
#include <nx/vms/client/mobile/camera/buttons/camera_buttons_model.h>
#include <nx/vms/client/mobile/camera/media_download_backend.h>
#include <nx/vms/client/mobile/camera/share_bookmark_backend.h>
#include <nx/vms/client/mobile/cameras_grid/cameras_grid_helper.h>
#include <nx/vms/client/mobile/event_search/models/parameters_visualization_model.h>
#include <nx/vms/client/mobile/event_search/utils/common_object_search_setup.h>
#include <nx/vms/client/mobile/maintenance/remote_log_manager.h>
#include <nx/vms/client/mobile/models/base_resource_tree_model.h>
#include <nx/vms/client/mobile/models/organization_tree_model.h>
#include <nx/vms/client/mobile/models/resource_tree_model.h>
#include <nx/vms/client/mobile/models/resource_tree_search_model.h>
#include <nx/vms/client/mobile/models/tree_view_model_adapter.h>
#include <nx/vms/client/mobile/push_notification/details/push_systems_selection_model.h>
#include <nx/vms/client/mobile/push_notification/push_notification_manager.h>
#include <nx/vms/client/mobile/push_notification/push_notification_model.h>
#include <nx/vms/client/mobile/push_notification/push_notification_provider.h>
#include <nx/vms/client/mobile/session/organization_session_manager.h>
#include <nx/vms/client/mobile/session/organization_structure_watcher.h>
#include <nx/vms/client/mobile/session/session_manager.h>
#include <nx/vms/client/mobile/session/ui_messages.h>
#include <nx/vms/client/mobile/timeline/object_data_adapter.h>
#include <nx/vms/client/mobile/timeline/objects_loader.h>
#include <nx/vms/client/mobile/ui/interactive_item_registry.h>
#include <nx/vms/client/mobile/ui/interactive_item_watcher.h>
#include <nx/vms/client/mobile/ui/saas_promo_backend.h>
#include <nx/vms/client/mobile/ui/ui_controller.h>
#include <nx/vms/client/mobile/utils/navigation_bar_utils.h>
#include <resources/camera_access_rights_helper.h>
#include <settings/qml_settings_adaptor.h>
#include <ui/models/systems_model.h>
#include <utils/developer_settings_helper.h>
#include <utils/mobile_app_info.h>
#include <watchers/available_cameras_watcher.h>
#include <watchers/cloud_system_information_watcher.h>

namespace nx::vms::client::mobile {

using namespace nx::client::mobile;

void registerMetaTypes()
{
    qRegisterMetaType<QnCloudSystemList>();
}

void registerQmlTypes()
{
    qmlRegisterUncreatableType<QnMobileAppInfo>("Nx.Mobile", 1, 0,
        "QnMobileAppInfo", "Cannot create an instance of QnMobileAppInfo.");

    qmlRegisterUncreatableType<nx::client::mobile::QmlSettingsAdaptor>(
        "Nx.Settings", 1, 0, "MobileSettings", "Cannot create an instance of MobileSettings.");

    qmlRegisterType<QnLayoutsModel>("Nx.Mobile", 1, 0, "QnLayoutsModel");
    qmlRegisterType<core::animation::KineticAnimation>("Nx.Core", 1, 0, "KineticAnimation");
    qmlRegisterType<QnCameraAccessRightsHelper>("Nx.Mobile", 1, 0, "QnCameraAccessRightsHelper");
    qmlRegisterUncreatableType<core::CloudStatusWatcher>(
        "nx.vms.client.core", 1, 0, "CloudStatusWatcher", "Use instance from the app context");
    qmlRegisterType<QnCloudSystemInformationWatcher>("Nx.Mobile", 1, 0,
        "QnCloudSystemInformationWatcher");
    qmlRegisterUncreatableType<core::UserWatcher>(
        "nx.vms.client.core", 1, 0, "UserWatcher",
        "Use UserWatcher instance from the System Context");
    qmlRegisterUncreatableType<QnAvailableCamerasWatcher>(
        "nx.vms.client.core", 1, 0, "QnAvailableCamerasWatcher",
        "Use QnAvailableCamerasWatcher instance from the System Context");

    qmlRegisterType<QnSystemsModel>("Nx.Models", 1, 0, "SystemsModel");
    qmlRegisterType<QnMobileClientUiController>("Nx.Mobile", 1, 0, "Controller");
    qmlRegisterType<nx::client::mobile::utils::DeveloperSettingsHelper>(
        "Nx.Settings", 1, 0, "DeveloperSettingsHelper");

    // Ptz related classes
    qmlRegisterUncreatableType<Ptz>("Nx.Mobile", 1, 0, "Ptz",
        "Cannot create an instance of Ptz class");
    qmlRegisterType<nx::client::mobile::ResourcePtzController>("Nx.Mobile", 1, 0, "PtzController");
    qmlRegisterType<nx::client::mobile::PtzPresetModel>("Nx.Mobile", 1, 0, "PtzPresetModel");
    qmlRegisterUncreatableMetaObject(nx::vms::api::ptz::staticMetaObject, "nx.vms.api", 1, 0,
        "PtzAPI", "PtzAPI is a namespace");

    BaseResourceTreeModel::registerQmlType();
    qmlRegisterType<nx::vms::client::mobile::ResourceTreeModel>(
        "nx.vms.client.mobile", 1, 0, "ResourceTreeModel");
    OrganizationTreeModel::registerQmlType();

    qmlRegisterType<nx::vms::client::mobile::ResourceTreeSearchModel>(
        "nx.vms.client.mobile", 1, 0, "ResourceTreeSearchModel");
    TreeViewModelAdapter::registerQmlType();

    core::CloudUrlHelper::registerSingletonType(
        utils::SystemUri::ReferralSource::MobileClient,
        utils::SystemUri::ReferralContext::WelcomePage);
    core::WatermarkWatcher::registerQmlType();
    nx::client::mobile::VoiceSpectrumItem::registerQmlType();
    nx::client::mobile::ChunkPositionWatcher::registerQmlType();
    AudioController::registerQmlType();
    PushNotificationManager::registerQmlType();
    details::PushSystemsSelectionModel::registerQmlType();
    NavigationBarUtils::registerQmlType();
    SessionManager::registerQmlType();
    OrganizationSessionManager::registerQmlType();
    OrganizationStructureWatcher::registerQmlType();
    UiMessages::registerQmlType();
    RemoteLogManager::registerQmlType();
    CommonObjectSearchSetup::registerQmlType();
    ParametersVisualizationModel::registerQmlType();
    CameraButtonController::registerQmlType();
    CameraButtonsModel::registerQmlType();
    MediaDownloadBackend::registerQmlType();
    SaasPromoBackend::registerQmlType();
    UiController::registerQmlType();
    ShareBookmarkBackend::registerQmlType();
    PushNotificationModel::registerQmlType();
    PushNotificationFilterModel::registerQmlType();
    PushNotificationProvider::registerQmlType();
    QnCameraListModel::registerQmlType();
    CamerasGridHelper::registerQmlType();
    timeline::ObjectsLoader::registerQmlTypes();
    ObjectDataAdapter::registerQmlType();
    InteractiveItemRegistry::registerQmlType();
    InteractiveItemWatcher::registerQmlType();

    qmlRegisterUncreatableMetaObject(nx::vms::api::staticMetaObject, "nx.vms.api", 1, 0,
        "API", "API is a namespace");
}

void initializeMetatypesInternal()
{
    core::initializeMetaTypes();
    registerMetaTypes();
}

void initializeQmlTypesInternal()
{
    core::registerQmlTypes();
    registerQmlTypes();
}

void initializeMetaTypes()
{
    static std::once_flag initialized;
    std::call_once(initialized, &initializeMetatypesInternal);
}

void initializeQmlTypes()
{
    static std::once_flag initialized;
    std::call_once(initialized, &initializeQmlTypesInternal);
}

} // namespace nx::vms::client::mobile
