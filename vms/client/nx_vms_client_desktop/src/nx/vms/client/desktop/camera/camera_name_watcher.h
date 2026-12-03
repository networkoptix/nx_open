// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QHash>
#include <QtCore/QObject>

#include <nx/utils/uuid.h>
#include <nx/vms/client/desktop/system_context_aware.h>

namespace nx::vms::client::desktop {

/** Caches Camera names by id and notifies when a cached name changes. */
class NX_VMS_CLIENT_DESKTOP_API CameraNameWatcher: public QObject, public SystemContextAware
{
    Q_OBJECT

public:
    explicit CameraNameWatcher(SystemContext* systemContext, QObject* parent = nullptr);
    virtual ~CameraNameWatcher() override;

    QString getCameraName(nx::Uuid cameraId);

signals:
    void cameraNameChanged(nx::Uuid cameraId);

private:
    QHash<nx::Uuid, QString> m_names;
};

} // namespace nx::vms::client::desktop
