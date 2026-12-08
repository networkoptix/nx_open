// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "pixelation_settings.h"

#include <core/resource_access/resource_access_manager.h>
#include <core/resource_access/resource_access_subject.h>
#include <nx/analytics/taxonomy/abstract_state_watcher.h>
#include <nx/vms/common/system_settings.h>

namespace nx::vms::common {

void PixelationSettings::updateObjectTypes()
{
    if (m_settings.isAllObjectTypes)
    {
        m_objectTypeIds.clear();
        return;
    }

    std::shared_ptr<analytics::taxonomy::AbstractState> state =
        m_analyticsTaxonomyStateWatcher->state();

    m_objectTypeIds.clear();

    for (const QString& objectTypeId: m_settings.objectTypeIds)
    {
        analytics::taxonomy::ObjectType* objectType =
            state->objectTypeById(objectTypeId.toStdString());
        if (!NX_ASSERT(objectType))
            continue;

        addObjectTypes(objectType);
    }
}

void PixelationSettings::addObjectTypes(analytics::taxonomy::ObjectType* objectType)
{
    m_objectTypeIds.insert(QString::fromStdString(objectType->id()));
    for (const auto& derivedTypeId: objectType->derivedTypes())
        addObjectTypes(derivedTypeId);
}

PixelationSettings::PixelationSettings(const SystemSettings* globalSettings,
    const QnResourceAccessManager* resourceAccessManager,
    const nx::analytics::taxonomy::AbstractStateWatcher* analyticsTaxonomyStateWatcher,
    QObject* parent):
    QObject(parent),
    m_resourceAccessManager(resourceAccessManager),
    m_analyticsTaxonomyStateWatcher(analyticsTaxonomyStateWatcher)
{
    updateObjectTypes();

    connect(globalSettings,
        &common::SystemSettings::pixelationSettingsChanged,
        this,
        [this, globalSettings]
        {
            m_settings = globalSettings->pixelationSettings();
            updateObjectTypes();
            emit settingsChanged();
        });

    connect(analyticsTaxonomyStateWatcher,
        &nx::analytics::taxonomy::AbstractStateWatcher::stateChanged,
        this,
        [this]
        {
            updateObjectTypes();
            emit settingsChanged();
        });
}

bool PixelationSettings::isPixelationRequired(
    const QnUserResourcePtr& user,
    const nx::Uuid& cameraId,
    const QString& objectTypeId) const
{
    const bool canViewUnredacted =
        m_resourceAccessManager->hasGlobalPermission(user, GlobalPermission::viewUnredactedVideo);

    const bool pixelateObject = objectTypeId.isNull() || m_settings.contains(objectTypeId);

    return !canViewUnredacted && !m_settings.excludeCameraIds.contains(cameraId) && pixelateObject;
}

bool PixelationSettings::isAllTypes() const
{
    return m_settings.isAllObjectTypes;
}

QSet<QString> PixelationSettings::objectTypeIds() const
{
    return m_objectTypeIds;
}

double PixelationSettings::intensity() const
{
    return m_settings.intensity;
}

void PixelationSettings::resetPixelationSettings()
{
    m_settings = {};
}

} // namespace nx::vms::common
