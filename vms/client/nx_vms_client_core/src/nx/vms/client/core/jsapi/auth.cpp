// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "auth.h"

#include <QtCore/QPointer>

#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/core/network/remote_connection.h>
#include <nx/vms/common/system_settings.h>

namespace nx::vms::client::core::jsapi {

Auth::Auth(SystemContext* systemContext, ConsentRequest consentRequest, QObject* parent):
    QObject(parent),
    SystemContextAware(systemContext),
    m_consentRequest(std::move(consentRequest))
{
}

QFuture<QString> Auth::sessionToken()
{
    if (!NX_ASSERT(m_consentRequest) || bearerToken().isEmpty())
        return QtFuture::makeReadyValueFuture(QString());

    // The request may show a modal dialog, and the object may be destroyed while it is open.
    const QPointer<Auth> guard(this);
    auto consent = m_consentRequest();
    if (!guard)
        return QtFuture::makeReadyValueFuture(QString());

    return consent.then(
        this, [this](bool allowed) { return allowed ? bearerToken() : QString(); });
}

QString Auth::cloudSystemId() const
{
    return systemSettings()->cloudSystemId();
}

QFuture<QString> Auth::cloudToken()
{
    if (!NX_ASSERT(m_consentRequest))
        return QtFuture::makeReadyValueFuture(QString());

    // The request may show a modal dialog, and the object may be destroyed while it is open.
    const QPointer<Auth> guard(this);
    auto consent = m_consentRequest();
    if (!guard)
        return QtFuture::makeReadyValueFuture(QString());

    return consent.then(this,
        [](bool allowed)
        {
            if (!allowed)
                return QString();

            return QString::fromStdString(
                qnCloudStatusWatcher->remoteConnectionCredentials().authToken.value);
        });
}

QString Auth::cloudHost() const
{
    return systemSettings()->cloudHost();
}

QString Auth::bearerToken() const
{
    const auto connection = this->connection();
    if (!connection)
        return {};

    const auto token = connection->credentials().authToken;
    return token.isBearerToken() ? QString::fromStdString(token.value) : QString();
}

} // namespace nx::vms::client::core::jsapi
