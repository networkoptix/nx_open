// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <string>
#include <utility>
#include <vector>

#include <QtCore/QPointer>

#include <nx/utils/coro/task.h>
#include <nx/utils/uuid.h>
#include <nx/vms/client/core/network/cloud_api.h>

namespace nx::vms::client::core {

/** Folders and Sites of an Organization, the way the Welcome Screen shows them. */
struct OrganizationStructureResult
{
    CloudResult<std::vector<GroupStructure>> groups;
    CloudResult<SystemList> systems;
};

/** Requests the Folders and the Sites of the Organization at once. Resumes on the main thread. */
inline nx::coro::Task<OrganizationStructureResult> cloudGetOrganizationStructure(
    QPointer<CloudStatusWatcher> statusWatcher, nx::Uuid organizationId)
{
    static constexpr int kSystemsPageSize = 1000;

    const std::string organizationPath =
        "/partners/api/v3/organizations/" + organizationId.toSimpleStdString();

    auto [groups, systems] = co_await stdexec::when_all(
        cloudGet<std::vector<GroupStructure>>(
            statusWatcher, organizationPath + "/groups_structure/"),
        cloudGet<SystemList>(statusWatcher,
            organizationPath + "/cloud_systems/user_systems/",
            nx::UrlQuery()
                .addQueryItem("rootOnly", "false")
                .addQueryItem("showAllStatuses", "true")
                .addQueryItem("page_size", kSystemsPageSize)));

    co_return OrganizationStructureResult{
        .groups = std::move(groups),
        .systems = std::move(systems),
    };
}

} // namespace nx::vms::client::core
