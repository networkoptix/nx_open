// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <utility>

#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtCore/QString>

#include <core/resource/resource_fwd.h>
#include <core/resource_access/resource_access_manager.h>
#include <nx/analytics/taxonomy/abstract_state_watcher.h>
#include <nx/analytics/taxonomy/object_type.h>
#include <nx/utils/uuid.h>
#include <nx/vms/api/data/pixelation_settings.h>
#include <nx/vms/common/system_settings.h>

namespace nx::vms::common {

/**
 * Pixelation Settings takes into account the current taxonomy, settings and permissions.
 */
class NX_VMS_COMMON_API PixelationSettings: public QObject
{
    Q_OBJECT

public:
    PixelationSettings(const SystemSettings* globalSettings,
        const QnResourceAccessManager* resourceAccessManager,
        const nx::analytics::taxonomy::AbstractStateWatcher* analyticsTaxonomyStateWatcher,
        QObject* parent = nullptr);

    bool isPixelationRequired(
        const QnUserResourcePtr& user,
        const nx::Uuid& cameraId,
        const QString& objectTypeId = {}) const;

    bool isAllTypes() const;
    QSet<QString> objectTypeIds() const;
    double intensity() const;

    void resetPixelationSettings();

signals:
    void settingsChanged();

private:
    void updateObjectTypes();
    void addObjectTypes(nx::analytics::taxonomy::ObjectType* objectType);

private:
    const QnResourceAccessManager* const m_resourceAccessManager;
    const nx::analytics::taxonomy::AbstractStateWatcher* const m_analyticsTaxonomyStateWatcher;
    QSet<QString> m_objectTypeIds;
    nx::vms::api::PixelationSettings m_settings;
};

} // namespace nx::vms::common
