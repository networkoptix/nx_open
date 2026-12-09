// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QCoreApplication>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>

#include <nx/cloud/db/client/data/system_data.h>
#include <nx/cloud/db/client/cdb_connection.h>
#include <nx/network/deprecated/asynchttpclient.h>
#include <nx/network/url/url_builder.h>
#include <nx/utils/coro/task.h>
#include <nx/utils/coro/task_utils.h>
#include <nx/utils/random.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/network/cloud_connection_factory.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>

namespace nx::vms::client::core {

// From channel_partners/src/partners/models.py in cloud_portal repository.
inline const nx::Uuid kChannelPartnerAdministratorId{"00000000-0000-4000-8000-000000000001"};
inline const nx::Uuid kChannelPartnerManagerId{"00000000-0000-4000-8000-000000000002"};
inline const nx::Uuid kChannelPartnerReportsViewerId{"00000000-0000-4000-8000-000000000003"};

inline const nx::Uuid kOrganizationAdministratorId{"00000000-0000-4000-8000-000000000001"};
inline const nx::Uuid kOrganizationSystemAdministratorId{"00000000-0000-4000-8000-000000000002"};
inline const nx::Uuid kOrganizationPowerUserId{"00000000-0000-4000-8000-000000000003"};
inline const nx::Uuid kOrganizationSystemHealthViewerId{"00000000-0000-4000-8000-000000000004"};
inline const nx::Uuid kOrganizationAdvancedViewerId{"00000000-0000-4000-8000-000000000005"};
inline const nx::Uuid kOrganizationViewerId{"00000000-0000-4000-8000-000000000006"};
inline const nx::Uuid kOrganizationLiveViewerId{"00000000-0000-4000-8000-000000000007"};

/** Channel partners of the user, a `ChannelPartnerList`. */
inline const std::string kChannelPartnersPath = "/partners/api/v3/channel_partners/";

/**
 * Organizations of the user, an `OrganizationList`. With `includeChildOrgs`, the ones of the
 * channel partner sub-channels too.
 */
inline const std::string kOrganizationsPath = "/partners/api/v3/organizations/";

struct ChannelPartner
{
    nx::Uuid id;
    std::string name;
    int partnerCount = 0;
    api::SaasState state = api::SaasState::uninitialized;
    api::SaasState effectiveState = api::SaasState::uninitialized;
    std::vector<nx::Uuid> ownRolesIds;

    bool operator==(const ChannelPartner&) const = default;
};
NX_REFLECTION_INSTRUMENT(ChannelPartner, (id)(name)(partnerCount)(state)(effectiveState) \
    (ownRolesIds))

struct ChannelPartnerList
{
    int count = 0;
    std::string next;
    std::string previous;
    std::vector<ChannelPartner> results;

    bool operator==(const ChannelPartnerList&) const = default;
};
NX_REFLECTION_INSTRUMENT(ChannelPartnerList, (count)(next)(previous)(results));

struct Organization
{
    nx::Uuid id;
    std::string name;
    int systemCount = 0;
    nx::Uuid channelPartner;
    api::SaasState state = api::SaasState::uninitialized;
    api::SaasState effectiveState = api::SaasState::uninitialized;
    std::string channelPartnerAccessLevel; //< Either UUID or "**REDACTED**".
    std::vector<nx::Uuid> ownRolesIds;

    bool operator==(const Organization& other) const = default;
};
NX_REFLECTION_INSTRUMENT(Organization, (id)(name)(systemCount)(channelPartner)(state) \
    (effectiveState)(channelPartnerAccessLevel)(ownRolesIds));

struct OrganizationList
{
    int count = 0;
    std::string next;
    std::string previous;
    std::vector<Organization> results;
};
NX_REFLECTION_INSTRUMENT(OrganizationList, (count)(next)(previous)(results));

struct GroupStructure
{
    nx::Uuid id;
    std::string name;
    nx::Uuid parentId;
    std::vector<GroupStructure> children;
    int systemCount = 0;

    bool operator==(const GroupStructure& other) const = default;
};
NX_REFLECTION_INSTRUMENT(GroupStructure, (id)(name)(parentId)(children)(systemCount));

struct SystemInOrganization
{
    nx::Uuid systemId;
    std::string name;
    std::string state;
    nx::Uuid groupId;
    api::SaasState effectiveState = api::SaasState::uninitialized;
    cloud::db::api::SystemStatus system_state = cloud::db::api::SystemStatus::invalid;

    bool operator==(const SystemInOrganization& other) const = default;
};
NX_REFLECTION_INSTRUMENT(SystemInOrganization, \
    (systemId)(name)(state)(groupId)(effectiveState)(system_state));

struct SystemList
{
    int count = 0;
    std::string next;
    std::string previous;
    std::vector<SystemInOrganization> results;
};
NX_REFLECTION_INSTRUMENT(SystemList, (count)(next)(previous)(results));

struct ChannelPartnerInStruct
{
    nx::Uuid id;
    std::string name;
    api::SaasState effectiveState = api::SaasState::uninitialized;
    std::vector<Organization> organizations;
    std::vector<ChannelPartnerInStruct> subChannels;
};
NX_REFLECTION_INSTRUMENT(ChannelPartnerInStruct, (id)(name)(effectiveState)(organizations)(subChannels));

struct ChannelStruct
{
    std::vector<Organization> organizations;
    std::vector<ChannelPartnerInStruct> channelPartners;

    bool operator==(const ChannelStruct&) const = default;
};
NX_REFLECTION_INSTRUMENT(ChannelStruct, (organizations)(channelPartners));

template<typename T>
using CloudResult = std::expected<T, nx::cloud::db::api::ResultCode>;

template<typename T>
concept Paginated = requires(T t) {
    { t.next } -> std::convertible_to<std::string>;
    { t.results } -> std::ranges::range;
};

// Makes a single GET request to the cloud API. Resumes on the main thread.
template<typename T>
nx::coro::Task<CloudResult<T>> cloudGetSinglePage(
    CloudStatusWatcher* statusWatcher,
    const std::string& path,
    const nx::UrlQuery& query = {})
{
    struct Awaiter
    {
        Awaiter(
            nx::cloud::db::client::Connection* connection,
            const std::string& path,
            const nx::UrlQuery& query)
            :
            m_connection(connection),
            m_path(path),
            m_query(query)
        {
        }

        bool await_ready() const { return false; }

        void await_suspend(std::coroutine_handle<> h)
        {
            auto g = nx::utils::ScopeGuard(
                [h]()
                {
                    QMetaObject::invokeMethod(
                        qApp,
                        [h]() mutable { h.resume(); },
                        Qt::QueuedConnection);
                });

            m_connection->requestsExecutor()->makeAsyncCall<T>(
                nx::network::http::Method::get,
                m_path,
                m_query,
                [this, g = std::move(g)](nx::cloud::db::api::ResultCode code, auto data) mutable
                {
                    if (code != nx::cloud::db::api::ResultCode::ok)
                        m_result = std::unexpected(code);
                    else
                        m_result = std::move(data);

                    // Resume the coroutine at the exit of the current scope.
                    auto runAtScopeExit = std::move(g);
                });
        }

        CloudResult<T> await_resume()
        {
            if (!m_result)
                return std::unexpected(nx::cloud::db::api::ResultCode::unknownError);

            auto result = std::move(*m_result);

            return result;
        }

        nx::cloud::db::client::Connection* const m_connection;
        std::string m_path;
        nx::UrlQuery m_query;
        std::optional<CloudResult<T>> m_result;
    };

    size_t retries = 3;

    using namespace std::chrono;
    static constexpr auto kMinRetryDelay = 500ms;
    static constexpr auto kMaxRetryDelay = 2000ms;

    for (;;)
    {
        if (!statusWatcher->cloudConnection()
            || statusWatcher->status() != CloudStatusWatcher::Online)
        {
            co_return std::unexpected(nx::cloud::db::api::ResultCode::networkError);
        }

        auto result = co_await Awaiter(statusWatcher->cloudConnection(), path, query);
        if (!result
            && result.error() == nx::cloud::db::api::ResultCode::tooManyRequests
            && retries > 0)
        {
            --retries;

            const auto jitter =
                milliseconds(
                    nx::utils::random::number<int>(
                        duration_cast<milliseconds>(kMinRetryDelay).count(),
                        duration_cast<milliseconds>(kMaxRetryDelay).count()));

            co_await coro::qtTimer(jitter);
            continue;
        }
        co_return result;
    }
}

// Makes a GET request to the cloud API. Resumes on the main thread. For non-paginated types,
// returns the result directly.
template<typename T> requires (!Paginated<T>)
nx::coro::Task<CloudResult<T>> cloudGet(
    CloudStatusWatcher* statusWatcher,
    const std::string& path,
    const nx::UrlQuery& query = {})
{
    co_return co_await cloudGetSinglePage<T>(statusWatcher, path, query);
}

// Makes a GET request to the cloud API for paginated types. Automatically fetches all pages and
// merges results.
template<Paginated T>
nx::coro::Task<CloudResult<T>> cloudGet(
    CloudStatusWatcher* statusWatcher,
    const std::string& path,
    const nx::UrlQuery& query = {})
{
    auto firstPage = co_await cloudGetSinglePage<T>(statusWatcher, path, query);
    if (!firstPage)
        co_return firstPage;

    T result = std::move(*firstPage);

    // Fetch remaining pages if pagination is present.
    std::string nextUrl = result.next;
    while (!nextUrl.empty())
    {
        // Extract path from the full URL (next contains absolute URL).
        QUrl url(QString::fromStdString(nextUrl));

        auto nextPage = co_await cloudGetSinglePage<T>(
            statusWatcher,
            url.path().toStdString(),
            nx::UrlQuery(QUrlQuery(url)));

        if (!nextPage)
            co_return nextPage;

        result.results.insert(
            result.results.end(),
            std::make_move_iterator(nextPage->results.begin()),
            std::make_move_iterator(nextPage->results.end()));

        result.next = nextPage->next;
        nextUrl = result.next;
    }

    co_return result;
}

} // namespace nx::vms::client::core
