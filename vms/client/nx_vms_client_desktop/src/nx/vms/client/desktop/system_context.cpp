// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "system_context.h"

#include <QtQml/QQmlEngine> //< For registering types.

#include <api/runtime_info_manager.h>
#include <client/client_message_processor.h>
#include <client/client_runtime_settings.h>
#include <common/common_globals.h>
#include <core/resource/resource.h>
#include <nx/branding.h>
#include <nx/vms/client/core/analytics/analytics_settings_manager_factory.h>
#include <nx/vms/client/core/analytics/analytics_taxonomy_manager.h>
#include <nx/vms/client/desktop/access/caching_access_controller.h>
#include <nx/vms/client/desktop/file_cache/local_image_cache.h>
#include <nx/vms/client/desktop/file_cache/server_file_cache.h>
#include <nx/vms/client/desktop/file_cache/server_notification_cache.h>
#include <nx/vms/client/desktop/ini.h>
#include <nx/vms/client/desktop/intercom/intercom_manager.h>
#include <nx/vms/client/desktop/license/videowall_license_validator.h>
#include <nx/vms/client/desktop/other_servers/other_servers_manager.h>
#include <nx/vms/client/desktop/resource/local_resources_initializer.h>
#include <nx/vms/client/desktop/resource/rest_api_helper.h>
#include <nx/vms/client/desktop/settings/system_specific_local_settings.h>
#include <nx/vms/client/desktop/settings/user_specific_settings.h>
#include <nx/vms/client/desktop/showreel/showreel_state_manager.h>
#include <nx/vms/client/desktop/statistics/statistics_sender.h>
#include <nx/vms/client/desktop/system_administration/watchers/logs_management_watcher.h>
#include <nx/vms/client/desktop/system_administration/watchers/non_editable_users_and_groups.h>
#include <nx/vms/client/desktop/system_health/default_password_cameras_watcher.h>
#include <nx/vms/client/desktop/system_health/system_health_state.h>
#include <nx/vms/client/desktop/system_logon/logic/delayed_data_loader.h>
#include <nx/vms/client/desktop/system_logon/logic/remote_session.h>
#include <nx/vms/client/desktop/utils/ldap_status_watcher.h>
#include <nx/vms/client/desktop/utils/server_remote_access_watcher.h>
#include <nx/vms/client/desktop/utils/user_notification_settings_manager.h>
#include <nx/vms/client/desktop/videowall/videowall_online_screens_watcher.h>
#include <nx/vms/client/desktop/virtual_camera/virtual_camera_manager.h>
#include <nx/vms/client/desktop/window_context.h>

#include "application_context.h"
#include "private/system_context_data_p.h"

namespace nx::vms::client::desktop {

namespace {

class SettingsRadassStorage: public AbstractRadassStorage, public SystemContextAware
{
public:
    SettingsRadassStorage(SystemContext* ctx): SystemContextAware(ctx)
    {}

    RadassModeByLayoutItemIdHash localModes() const override
    {
        return systemContext()->localSettings()->localLayoutItemRadassModes();
    }
    void setLocalModes(const RadassModeByLayoutItemIdHash& modes) override
    {
        systemContext()->localSettings()->localLayoutItemRadassModes = modes;
    }
    RadassModeByLayoutItemIdHash cloudModes() const override
    {
        return systemContext()->userSettings()->crossSiteLayoutItemRadassModes();
    }
    void setCloudModes(const RadassModeByLayoutItemIdHash& modes) override
    {
        systemContext()->userSettings()->crossSiteLayoutItemRadassModes = modes;
    }
};

nx::vms::api::RuntimeData createLocalRuntimeInfo(SystemContext* q)
{
    nx::vms::api::RuntimeData runtimeData;
    runtimeData.peer.id = q->peerId();
    runtimeData.peer.peerType = appContext()->localPeerType();
    runtimeData.peer.dataFormat = appContext()->serializationFormat();
    runtimeData.brand = ini().developerMode ? QString() : nx::branding::brand();
    runtimeData.customization = ini().developerMode ? QString() : nx::branding::customization();
    runtimeData.videoWallInstanceGuid = appContext()->videoWallInstanceId();
    return runtimeData;
}

} // namespace

SystemContext::SystemContext(Mode mode, nx::Uuid peerId, QObject* parent):
    base_type(mode, peerId, parent),
    d(new Private{.q = this})
{
    if (mode == Mode::client || mode == Mode::unitTests)
        resetAccessController(new CachingAccessController(this));

    d->otherServersManager = std::make_unique<OtherServersManager>(this);
    d->cameraNameWatcher = std::make_unique<CameraNameWatcher>(this);

    switch (mode)
    {
        case Mode::client:
            runtimeInfoManager()->updateLocalItem(
                [runtimeInfo = createLocalRuntimeInfo(this)](auto* data)
                {
                    *data = runtimeInfo;
                    return true;
                });
            d->videoWallOnlineScreensWatcher = std::make_unique<VideoWallOnlineScreensWatcher>(
                this);

            d->statisticsSender = std::make_unique<StatisticsSender>(this);
            d->virtualCameraManager = std::make_unique<VirtualCameraManager>(this);
            // TODO: FIXME! #vkutin Investigate whether this affects the new mechanism without
            // LayoutSnapshotManager. Previously, LocalResourcesInitializer must have been created
            // before LayoutSnapshotManager to avoid modifying layouts after they are opened.
            d->localResourcesInitializer = std::make_unique<LocalResourcesInitializer>(this);
            d->showreelStateManager = std::make_unique<ShowreelStateManager>(this);
            d->integrationSettingsWatcher = std::make_unique<IntegrationSettingsWatcher>(this);
            d->logsManagementWatcher = std::make_unique<LogsManagementWatcher>(this);
            d->mediaServerStatisticsManager = std::make_unique<QnMediaServerStatisticsManager>(
                this);
            d->restApiHelper = std::make_unique<RestApiHelper>(this);
            d->localSettings = std::make_unique<SystemSpecificLocalSettings>(this);
            d->userSettings = std::make_unique<UserSpecificSettings>(this);
            d->delayedDataLoader = std::make_unique<DelayedDataLoader>(this);
            d->ldapStatusWatcher = std::make_unique<LdapStatusWatcher>(this);
            d->nonEditableUsersAndGroups = std::make_unique<NonEditableUsersAndGroups>(this);
            d->defaultPasswordCamerasWatcher = std::make_unique<DefaultPasswordCamerasWatcher>(
                this);
            d->localImageCache = std::make_unique<LocalImageCache>();
            d->serverImageCache = std::make_unique<ServerFileCache>(
                this, Qn::kWallpapersFolder);
            d->serverNotificationCache = std::make_unique<ServerNotificationCache>(this);
            d->serverRemoteAccessWatcher = std::make_unique<ServerRemoteAccessWatcher>(this);
            d->userNotificationSettingsManager =
                std::make_unique<UserNotificationSettingsManager>(this);
            d->storageLocationCameraController = std::make_unique<StorageLocationCameraController>(this);
            d->radassResourceManager = std::make_unique<RadassResourceManager>(
                std::make_unique<SettingsRadassStorage>(this));
            d->analyticsSettingsManager =
                core::AnalyticsSettingsManagerFactory::createAnalyticsSettingsManager(this);
            d->licenseHealthWatcher = std::make_unique<LicenseHealthWatcher>(licensePool());
            d->videoWallLicenseUsageHelper =
                std::make_unique<nx::vms::license::VideoWallLicenseUsageHelper>(this);
            d->videoWallLicenseUsageHelper->setCustomValidator(
                std::make_unique<license::VideoWallLicenseValidator>(this));

            break;

        case Mode::crossSystem:
            d->mediaServerStatisticsManager = std::make_unique<QnMediaServerStatisticsManager>(
                this);
            break;

        case Mode::cloudLayouts:
            break;

        case Mode::unitTests:
            d->nonEditableUsersAndGroups = std::make_unique<NonEditableUsersAndGroups>(this);
            break;

        case Mode::server:
            break;
    }

    connect(this, &SystemContext::userChanged, this,
        [this](const QnUserResourcePtr& user)
        {
            if (d->virtualCameraManager)
                d->virtualCameraManager->setCurrentUser(user);
        });
}

SystemContext::~SystemContext()
{
}

void SystemContext::registerQmlType()
{
    qmlRegisterUncreatableType<SystemContext>("nx.vms.client.desktop", 1, 0, "SystemContext",
        "Cannot create instance of SystemContext.");
}

SystemContext* SystemContext::fromResource(const QnResourcePtr& resource)
{
    if (!resource)
        return {};

    return dynamic_cast<SystemContext*>(resource->systemContext());
}

BookmarkTagsWatcher* SystemContext::bookmarkTagWatcher() const
{
    return d->bookmarkTagWatcher.get();
}

CameraNameWatcher* SystemContext::cameraNameWatcher() const
{
    return d->cameraNameWatcher.get();
}

DesktopCameraConnectionController* SystemContext::desktopCameraConnectionController()
{
    return d->desktopCameraConnectionController.get();
}

DesktopCameraStubController* SystemContext::desktopCameraStubController()
{
    return d->desktopCameraStubController.get();
}

VideoWallOnlineScreensWatcher* SystemContext::videoWallOnlineScreensWatcher() const
{
    return d->videoWallOnlineScreensWatcher.get();
}

LdapStatusWatcher* SystemContext::ldapStatusWatcher() const
{
    return d->ldapStatusWatcher.get();
}

NonEditableUsersAndGroups* SystemContext::nonEditableUsersAndGroups() const
{
    return d->nonEditableUsersAndGroups.get();
}

VirtualCameraManager* SystemContext::virtualCameraManager() const
{
    return d->virtualCameraManager.get();
}

ShowreelStateManager* SystemContext::showreelStateManager() const
{
    return d->showreelStateManager.get();
}

LogsManagementWatcher* SystemContext::logsManagementWatcher() const
{
    return d->logsManagementWatcher.get();
}

QnMediaServerStatisticsManager* SystemContext::mediaServerStatisticsManager() const
{
    return d->mediaServerStatisticsManager.get();
}

SystemSpecificLocalSettings* SystemContext::localSettings() const
{
    return d->localSettings.get();
}

UserSpecificSettings* SystemContext::userSettings() const
{
    return d->userSettings.get();
}

RestApiHelper* SystemContext::restApiHelper() const
{
    return d->restApiHelper.get();
}

OtherServersManager* SystemContext::otherServersManager() const
{
    return d->otherServersManager.get();
}

common::SessionTokenHelperPtr SystemContext::getSessionTokenHelper() const
{
    return d->restApiHelper->getSessionTokenHelper();
}

DefaultPasswordCamerasWatcher* SystemContext::defaultPasswordCamerasWatcher() const
{
    return d->defaultPasswordCamerasWatcher.get();
}

SystemHealthState* SystemContext::systemHealthState() const
{
    return d->systemHealthState.get();
}

LocalImageCache* SystemContext::localImageCache() const
{
    return d->localImageCache.get();
}

ServerFileCache* SystemContext::serverImageCache() const
{
    return d->serverImageCache.get();
}

ServerNotificationCache* SystemContext::serverNotificationCache() const
{
    return d->serverNotificationCache.get();
}

UserNotificationSettingsManager* SystemContext::userNotificationSettingsManager() const
{
    return d->userNotificationSettingsManager.get();
}

StorageLocationCameraController* SystemContext::storageLocationCameraController() const
{
    return d->storageLocationCameraController.get();
}

RadassResourceManager* SystemContext::radassResourceManager() const
{
    return d->radassResourceManager.get();
}

core::AnalyticsSettingsManager* SystemContext::analyticsSettingsManager() const
{
    return d->analyticsSettingsManager.get();
}

nx::vms::license::VideoWallLicenseUsageHelper* SystemContext::videoWallLicenseUsageHelper() const
{
    return d->videoWallLicenseUsageHelper.get();
}

void SystemContext::setMessageProcessor(QnCommonMessageProcessor* messageProcessor)
{
    base_type::setMessageProcessor(messageProcessor);

    if (mode() != Mode::client)
        return;

    auto clientMessageProcessor = qobject_cast<QnClientMessageProcessor*>(messageProcessor);
    if (!NX_ASSERT(clientMessageProcessor, "Invalid message processor type"))
        return;

    d->otherServersManager->setMessageProcessor(clientMessageProcessor);
    d->logsManagementWatcher->setMessageProcessor(clientMessageProcessor);
    d->serverNotificationCache->setMessageProcessor(clientMessageProcessor);
    d->intercomManager = std::make_unique<IntercomManager>(this);
    d->systemHealthState = std::make_unique<SystemHealthState>(this);
    d->desktopCameraStubController = std::make_unique<DesktopCameraStubController>(this);
    d->bookmarkTagWatcher = std::make_unique<BookmarkTagsWatcher>(this);
    d->serverPortWatcher = std::make_unique<ServerPortWatcher>(this);

    // Desktop camera must work in the normal mode only.
    if (appContext()->runtimeSettings()->isDesktopMode())
    {
        d->desktopCameraConnectionController =
            std::make_unique<DesktopCameraConnectionController>(this);
    }
}

} // namespace nx::vms::client::desktop
