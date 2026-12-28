// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "cloud_systems_source.h"

#include <QtCore/QVector>

#include <nx/utils/log/log.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/cross_system/cloud_cross_system_context.h>
#include <nx/vms/client/core/cross_system/cloud_cross_system_manager.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/client/core/system_finder/system_description.h>
#include <nx/vms/common/system_settings.h>

namespace nx::vms::client::core {
namespace entity_resource_tree {

namespace {

QString connectedCloudSystemId()
{
    return appContext()->currentSystemContext()->globalSettings()->cloudSystemId();
}

/**
 * Whether the Site belongs to the source: either to the Organization, or, if the Organization
 * is not specified, to the Sites other than the connected one.
 */
bool isAcceptable(
    const QString& systemId, nx::Uuid organizationId, const QString& connectedSystemId)
{
    const auto systemContext = appContext()->cloudCrossSystemManager()->systemContext(systemId);
    const auto systemDescription = systemContext->systemDescription();

    if (systemDescription->isPending())
        return false;

    return organizationId.isNull()
        ? systemId != connectedSystemId
        : systemDescription->organizationId() == organizationId;
}

QVector<QString> getCloudSystemsIds(nx::Uuid organizationId)
{
    QVector<QString> result;

    const auto connectedSystemId = connectedCloudSystemId();
    for (const auto& systemId: appContext()->cloudCrossSystemManager()->cloudSystems())
    {
        if (isAcceptable(systemId, organizationId, connectedSystemId))
            result.append(systemId);
    }

    return result;
}

} // namespace

CloudSystemsSource::CloudSystemsSource(nx::Uuid organizationId):
    m_organizationId(organizationId)
{
    initializeRequest =
        [this]
        {
            const auto cloudSystemsManager = appContext()->cloudCrossSystemManager();
            const bool isUnitTestsEnvironment = !cloudSystemsManager;
            if (isUnitTestsEnvironment)
                return;

            m_connectionsGuard.add(QObject::connect(cloudSystemsManager,
                &core::CloudCrossSystemManager::systemFound,
                [this](const QString& systemId)
                {
                    if (isAcceptable(systemId, m_organizationId, connectedCloudSystemId()))
                    {
                        NX_VERBOSE(this, "New cloud system added: %1", systemId);
                        (*addKeyHandler)(systemId);
                    }
                }));

            // The context of the Site is destroyed right after this signal, so the entities which
            // use it are removed before.
            m_connectionsGuard.add(QObject::connect(cloudSystemsManager,
                &core::CloudCrossSystemManager::systemAboutToBeLost,
                [this](const QString& systemId)
                {
                    NX_VERBOSE(this, "Cloud system lost: %1", systemId);
                    (*removeKeyHandler)(systemId);
                }));

            setKeysHandler(getCloudSystemsIds(m_organizationId));
        };
}

} // namespace entity_resource_tree
} // namespace nx::vms::client::desktop
