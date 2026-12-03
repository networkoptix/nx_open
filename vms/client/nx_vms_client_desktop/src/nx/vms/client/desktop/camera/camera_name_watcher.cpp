// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "camera_name_watcher.h"

#include <core/resource/camera_resource.h>
#include <core/resource/resource_display_info.h>
#include <core/resource_management/resource_pool.h>
#include <nx/utils/log/format.h>

namespace nx::vms::client::desktop {

CameraNameWatcher::CameraNameWatcher(SystemContext* systemContext, QObject* parent):
    QObject(parent),
    SystemContextAware(systemContext)
{
    connect(resourcePool(),
        &QnResourcePool::resourcesRemoved,
        this,
        [this](const QnResourceList& resources)
        {
            for (const auto& resource: resources)
            {
                if (m_names.remove(resource->getId()))
                    disconnect(resource.data(), nullptr, this, nullptr);
            }
        });
}

CameraNameWatcher::~CameraNameWatcher()
{
}

QString CameraNameWatcher::getCameraName(nx::Uuid cameraId)
{
    const auto it = m_names.find(cameraId);
    if (it != m_names.end())
        return *it;

    const auto cameraResource = resourcePool()->getResourceById<QnVirtualCameraResource>(cameraId);
    if (!cameraResource)
        return nx::format("<%1>", tr("Removed camera"));

    connect(cameraResource.data(),
        &QnVirtualCameraResource::nameChanged,
        this,
        [this, cameraId](const QnResourcePtr& resource)
        {
            const auto newName = QnResourceDisplayInfo(resource).toString(Qn::RI_NameOnly);
            m_names[cameraId] = newName;
            emit cameraNameChanged(cameraId);
        });

    const auto cameraName = QnResourceDisplayInfo(cameraResource).toString(Qn::RI_NameOnly);
    m_names[cameraId] = cameraName;
    return cameraName;
}

} // namespace nx::vms::client::desktop
