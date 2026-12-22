// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "organizations_model_mock.h"

#include <QtCore/QJsonDocument>
#include <QtQml/qqml.h>

#include <nx/reflect/json.h>
#include <nx/utils/log/assert.h>
#include <nx/vms/client/core/network/cloud_api.h>

namespace nx::vms::client::mobile::test {

namespace {

struct OrganizationData
{
    core::Organization organization;
    std::vector<core::GroupStructure> structure;
    std::vector<core::SystemInOrganization> systems;
};
NX_REFLECTION_INSTRUMENT(OrganizationData, (organization)(structure)(systems))

} // namespace

OrganizationsModelMock::OrganizationsModelMock(QObject* parent): base_type(parent)
{
}

void OrganizationsModelMock::setOrganizations(const QVariantList& organizations)
{
    auto [data, result] = nx::reflect::json::deserialize<std::vector<OrganizationData>>(
        QJsonDocument::fromVariant(organizations).toJson(QJsonDocument::Compact).toStdString());

    if (!NX_ASSERT(result.success, result.errorDescription))
        return;

    core::OrganizationList list{.count = static_cast<int>(data.size())};
    for (const auto& item: data)
        list.results.push_back(item.organization);

    base_type::setOrganizations(list, /*parentId*/ {});

    for (auto& item: data)
    {
        for (auto& system: item.systems)
            system.system_state = nx::cloud::db::api::SystemStatus::activated;

        setOrgStructure(item.organization.id, item.structure);
        setOrgSystems(item.organization.id, item.systems);
    }
}

void OrganizationsModelMock::registerQmlType()
{
    qmlRegisterType<OrganizationsModelMock>("Nx.Test", 1, 0, "OrganizationsModelMock");
}

} // namespace nx::vms::client::mobile::test
