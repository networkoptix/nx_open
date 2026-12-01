// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "device_agent_settings_adapter.h"

#include <core/resource/camera_resource.h>
#include <core/resource_management/resource_pool.h>
#include <nx/utils/log/log.h>
#include <nx/vms/client/core/analytics/analytics_settings_manager.h>
#include <nx/vms/client/core/analytics/analytics_settings_multi_listener.h>
#include <nx/vms/client/desktop/analytics/analytics_actions_helper.h>
#include <nx/vms/client/desktop/common/utils/camera_web_authenticator.h>
#include <nx/vms/client/desktop/system_context.h>

#include "../flux/camera_settings_dialog_state.h"
#include "../flux/camera_settings_dialog_store.h"

namespace nx::vms::client::desktop {

using namespace nx::vms::common;

class DeviceAgentSettingsAdapter::Private
{
public:
    QWidget* parent = nullptr;
    CameraSettingsDialogStore* store = nullptr;
    QnVirtualCameraResourcePtr camera;
    std::unique_ptr<core::AnalyticsSettingsMultiListener> settingsListener;
    QMetaObject::Connection applyingChangesConnection;
};

DeviceAgentSettingsAdapter::DeviceAgentSettingsAdapter(
    CameraSettingsDialogStore* store,
    WindowContext* context,
    QWidget* parent)
    :
    base_type(parent),
    WindowContextAware(context),
    d(new Private())
{
    d->store = store;
    d->parent = parent;
}

DeviceAgentSettingsAdapter::~DeviceAgentSettingsAdapter()
{
}

void DeviceAgentSettingsAdapter::setCamera(const QnVirtualCameraResourcePtr& camera)
{
    if (d->camera != camera)
    {
        disconnect(d->applyingChangesConnection);
        d->camera = camera;

        if (camera)
        {
            auto settingsManager = SystemContext::fromResource(camera)->analyticsSettingsManager();
            d->applyingChangesConnection = connect(settingsManager,
                &core::AnalyticsSettingsManager::applyingChangesChanged,
                this,
                &DeviceAgentSettingsAdapter::applyingChangesChanged);

            d->settingsListener = std::make_unique<core::AnalyticsSettingsMultiListener>(
                settingsManager,
                camera,
                core::AnalyticsSettingsMultiListener::ListenPolicy::allEngines);

            connect(
                d->settingsListener.get(),
                &core::AnalyticsSettingsMultiListener::dataChanged,
                this,
                [this](const nx::Uuid& engineId, const core::DeviceAgentData& data)
                {
                    d->store->resetDeviceAgentData(engineId, data, /*replaceUser*/ false);
                });

            connect(
                d->settingsListener.get(),
                &core::AnalyticsSettingsMultiListener::previewDataReceived,
                this,
                [this](const nx::Uuid& engineId, const core::DeviceAgentData& data)
                {
                    d->store->resetDeviceAgentData(engineId, data, /*replaceUser*/ true);
                });

            connect(
                d->settingsListener.get(),
                &core::AnalyticsSettingsMultiListener::actionResultReceived,
                this,
                [this, camera](const nx::Uuid& engineId, const api::AnalyticsActionResult& result)
                {
                    const CameraSettingsDialogState& state = d->store->state();
                    std::shared_ptr<CameraWebAuthenticator> authenticator =
                        std::make_shared<CameraWebAuthenticator>(
                            camera,
                            result.actionUrl,
                            state.credentials.login.valueOr(QString{}),
                            state.credentials.password.valueOr(QString{}));

                    AnalyticsActionsHelper::processResult(
                        result,
                        windowContext(),
                        camera->resourcePool()->getResourceById(engineId),
                        authenticator,
                        d->parent);
                });
        }
        else
        {
            d->settingsListener.reset();
        }
    }
}

bool DeviceAgentSettingsAdapter::settingsPending() const
{
    if (!d->camera)
        return false;

    const auto manager = SystemContext::fromResource(d->camera)->analyticsSettingsManager();
    const bool applying = manager && manager->isApplyingChanges(d->camera->getId());
    return d->store->state().analyticsSettingsPending(applying);
}

void DeviceAgentSettingsAdapter::applySettings()
{
    if (!d->camera)
        return;

    auto settingsManager = SystemContext::fromResource(d->camera)->analyticsSettingsManager();
    if (!settingsManager)
        return;

    const nx::Uuid cameraId = d->camera->getId();

    const auto& settingsByEngineId = d->store->state().analytics.settingsByEngineId;
    QHash<core::DeviceAgentId, QPair<QJsonObject, QJsonObject>> settingsToSet;

    for (auto it = settingsByEngineId.begin(); it != settingsByEngineId.end(); ++it)
    {
        if (it->draft)
        {
            const auto values = it->values();
            const auto model = it->model.get();
            settingsToSet.insert(core::DeviceAgentId{cameraId, it.key()}, {values, model});
            NX_VERBOSE(this, "Applying changes:\nValues: %1\nModel: %2", values, model);
        }
    }

    settingsManager->applyChanges(settingsToSet);
}

void DeviceAgentSettingsAdapter::refreshSettings()
{
    if (!d->camera)
        return;

    auto settingsManager = SystemContext::fromResource(d->camera)->analyticsSettingsManager();
    if (!settingsManager)
        return;

    const nx::Uuid& cameraId = d->camera->getId();
    for (const nx::Uuid& engineId: d->store->state().analytics.enabledEngines())
        settingsManager->refreshSettings(core::DeviceAgentId{cameraId, engineId});
}

std::unordered_map<nx::Uuid, core::DeviceAgentData> DeviceAgentSettingsAdapter::dataByEngineId() const
{
    std::unordered_map<nx::Uuid, core::DeviceAgentData> result;
    if (!d->settingsListener)
        return result;

    for (const auto& engineId: d->settingsListener->engineIds())
        result.emplace(engineId, d->settingsListener->data(engineId));
    return result;
}

} // namespace nx::vms::client::desktop
