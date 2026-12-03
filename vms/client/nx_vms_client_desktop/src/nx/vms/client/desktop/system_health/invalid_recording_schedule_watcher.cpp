// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "invalid_recording_schedule_watcher.h"

#include <core/resource/camera_resource.h>
#include <core/resource_management/resource_pool.h>
#include <nx/vms/client/core/resource/camera_resource.h>
#include <nx/vms/client/core/resource/session_resources_signal_listener.h>
#include <nx/vms/client/desktop/system_context.h>

namespace nx::vms::client::desktop {

namespace {

bool isScheduleValid(const core::CameraResourcePtr& camera)
{
    return !camera->isScheduleEnabled()
        || !camera->supportsSchedule()
        || camera->canApplySchedule(camera->getScheduleTasks());
}

} // namespace

struct InvalidRecordingScheduleWatcher::Private
{
    explicit Private(InvalidRecordingScheduleWatcher* owner):
        q(owner)
    {
    }

    bool addCameraIfScheduleIsInvalid(const core::CameraResourcePtr& camera)
    {
        if (isScheduleValid(camera))
            return false;

        if (camerasWithInvalidSchedule.contains(camera))
            return false;

        camerasWithInvalidSchedule.insert(camera);
        return true;
    }

    void handleCameraChanged(const core::CameraResourcePtr& camera)
    {
        bool changed = false;
        if (isScheduleValid(camera))
        {
            changed = camerasWithInvalidSchedule.remove(camera);
        }
        else
        {
            changed = !camerasWithInvalidSchedule.contains(camera);
            camerasWithInvalidSchedule.insert(camera);
        }

        if (changed)
            emit q->camerasChanged();
    }

    InvalidRecordingScheduleWatcher* const q;
    QnVirtualCameraResourceSet camerasWithInvalidSchedule;
};

InvalidRecordingScheduleWatcher::InvalidRecordingScheduleWatcher(
    SystemContext* systemContext,
    QObject* parent)
    :
    base_type(parent),
    SystemContextAware(systemContext),
    d(new Private(this))
{
    auto camerasListener =
        new core::SessionResourcesSignalListener<core::CameraResource>(systemContext, this);

    camerasListener->setOnAddedHandler(
        [this](const core::CameraResourceList& cameras)
        {
            bool changed = false;
            for (const auto& camera: cameras)
                changed |= d->addCameraIfScheduleIsInvalid(camera);

            if (changed)
                emit camerasChanged();
        });

    camerasListener->setOnRemovedHandler(
        [this](const core::CameraResourceList& cameras)
        {
            bool changed = false;
            for (const auto& camera: cameras)
                changed |= d->camerasWithInvalidSchedule.remove(camera);

            if (changed)
                emit camerasChanged();
        });

    auto handleCameraChanged = [this](const core::CameraResourcePtr& camera)
    {
        d->handleCameraChanged(camera);
    };

    camerasListener->addOnSignalHandler(&QnVirtualCameraResource::scheduleEnabledChanged,
        handleCameraChanged);
    camerasListener->addOnSignalHandler(&QnVirtualCameraResource::scheduleTasksChanged,
        handleCameraChanged);
    camerasListener->addOnSignalHandler(&QnVirtualCameraResource::statusFlagsChanged,
        handleCameraChanged);
    camerasListener->addOnSignalHandler(&QnVirtualCameraResource::disableDualStreamingChanged,
        handleCameraChanged);
    camerasListener->addOnSignalHandler(&QnVirtualCameraResource::motionTypeChanged,
        handleCameraChanged);
    camerasListener->addOnSignalHandler(
        &QnVirtualCameraResource::compatibleObjectTypesMaybeChanged,
        handleCameraChanged);

    const auto handlePropertyChanged =
        [handleCameraChanged](const core::CameraResourcePtr& camera, const QString& key)
    {
        if (key == nx::vms::api::device_properties::kStreamUrls
            || key == nx::vms::api::device_properties::kMediaStreams
            || key == nx::vms::api::device_properties::kMotionStreamKey
            || key == nx::vms::api::device_properties::kForcedMotionDetectionKey
            || key == nx::vms::api::device_properties::kDontRecordSecondaryStreamKey)
        {
            handleCameraChanged(camera);
        }
    };

    camerasListener->addOnPropertyChangedHandler(handlePropertyChanged);

    camerasListener->start();
}

InvalidRecordingScheduleWatcher::~InvalidRecordingScheduleWatcher()
{
}

QnVirtualCameraResourceSet InvalidRecordingScheduleWatcher::camerasWithInvalidSchedule() const
{
    return d->camerasWithInvalidSchedule;
}

} // namespace nx::vms::client::desktop
