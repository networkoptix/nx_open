// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "window_context.h"

#include <QtQml/QQmlComponent>
#include <QtQuick/QQuickWindow>

#include <mobile_client/mobile_client_ui_controller.h>
#include <mobile_client/mobile_client_uri_handler.h>
#include <nx/build_info.h>
#include <nx/network/address_resolver.h>
#include <nx/network/cloud/cloud_connect_controller.h>
#include <nx/network/cloud/tunnel/outgoing_tunnel_pool.h>
#include <nx/network/socket_global.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/core/network/network_module.h>
#include <nx/vms/client/core/network/remote_connection_error_strings.h>
#include <nx/vms/client/core/settings/client_core_settings.h>
#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/maintenance/remote_log_manager.h>
#include <nx/vms/client/mobile/push_notification/push_notification_manager.h>
#include <nx/vms/client/mobile/session/organization_session_manager.h>
#include <nx/vms/client/mobile/session/session_manager.h>
#include <nx/vms/client/mobile/system_context.h>
#include <nx/vms/client/mobile/ui/cloud_action_handler.h>
#include <nx/vms/client/mobile/ui/interactive_item_registry.h>
#include <nx/vms/client/mobile/ui/ui_controller.h>
#include <settings/qml_settings_adaptor.h>
#include <ui/texture_size_helper.h>
#include <ui/window_utils.h>

namespace nx::vms::client::mobile {

struct WindowContext::Private
{
    WindowContext* const q;
    const std::unique_ptr<SessionManager> sessionManager;
    const std::unique_ptr<OrganizationSessionManager> organizationSessionManager;

    std::unique_ptr<RemoteLogManager> remoteLogManager;
    std::unique_ptr<InteractiveItemRegistry> interactiveItemRegistry;
    std::unique_ptr<UiController> uiController;
    std::unique_ptr<CloudActionHandler> cloudActionHandler;

    // TODO: #ynikitenkov Move to the application context.
    std::unique_ptr<QnMobileClientUriHandler> uriHandler;

    QPointer<QQuickWindow> mainWindow;

    std::unique_ptr<QnMobileClientUiController> deprecatedUiController;

    QPointer<SystemContext> mainSystemContext;

    void initializeDepricatedClasses();
    void initializeMainWindow();
    void initializeCloudStatusHandling();
};

void WindowContext::Private::initializeDepricatedClasses()
{
    deprecatedUiController = std::make_unique<QnMobileClientUiController>(q);
}

void WindowContext::Private::initializeMainWindow()
{
    uiController = std::make_unique<UiController>(q);

    const auto engine = appContext()->qmlEngine();
    QQmlComponent mainComponent(engine, QUrl("main.qml"));
    mainWindow = qobject_cast<QQuickWindow*>(mainComponent.create());

    if (!nx::build_info::isMobilePlatform() && mainWindow)
    {
        mainWindow->setWidth(380);
        mainWindow->setHeight(650);
        mainWindow->raise();
    }

    if (!mainComponent.errors().isEmpty())
        qWarning() << mainComponent.errorString();

    prepareWindow();
}

void WindowContext::Private::initializeCloudStatusHandling()
{
    const auto watcher = appContext()->cloudStatusWatcher();
    connect(watcher, &core::CloudStatusWatcher::statusChanged, q,
        [this, watcher]()
        {
            if (watcher->status() != core::CloudStatusWatcher::LoggedOut)
                return;

            const auto settings = appContext()->coreSettings();
            settings->digestCloudPassword = {};

            const auto& data = settings->lastConnection();
            if (data.url.scheme() == Session::kCloudUrlScheme
                || nx::network::SocketGlobals::addressResolver().isCloudHostname(data.url.host()))
            {
                q->sessionManager()->stopSessionByUser();
            }
        });

    connect(watcher, &core::CloudStatusWatcher::forcedLogout, q,
        [this]()
        {
            const auto description =
                core::errorDescription(core::RemoteConnectionErrorCode::cloudSessionExpired, {}, {});
            emit q->deprecatedUiController()->genericError(
                description.shortText, description.longText);
        });
}

//-------------------------------------------------------------------------------------------------

WindowContext::WindowContext(QObject* parent):
    base_type(parent),
    d{new Private{
        .q = this,
        .sessionManager = std::make_unique<SessionManager>(this),
        .organizationSessionManager = std::make_unique<OrganizationSessionManager>(),
    }}
{
    nx::network::SocketGlobals::cloud().outgoingTunnelPool().assignOwnPeerId(
        "mc", appContext()->peerId());

    d->remoteLogManager = std::make_unique<RemoteLogManager>();
    d->interactiveItemRegistry = std::make_unique<InteractiveItemRegistry>();
    d->initializeDepricatedClasses();
    d->initializeMainWindow();
    d->initializeCloudStatusHandling();
    d->cloudActionHandler = std::make_unique<CloudActionHandler>(this);

    d->uriHandler = std::make_unique<QnMobileClientUriHandler>(d->deprecatedUiController.get());

    connect(appContext()->pushManager(),
        &PushNotificationManager::showPushActivateErrorMessage,
        d->deprecatedUiController.get(),
        &QnMobileClientUiController::genericError);

    connect(d->sessionManager.get(), &SessionManager::hasSessionChanged, this,
        []() { appContext()->settings()->clear("selectedObjectsType"); });

    // The modes are exclusive: a Site session ends the Organization one.
    connect(d->sessionManager.get(),
        &SessionManager::hasSessionChanged,
        this,
        [this]()
        {
            if (d->sessionManager->hasSession())
                d->organizationSessionManager->logOut();
        });
}

WindowContext::~WindowContext()
{
    sessionManager()->setSuspended(true);

    d->sessionManager->resetSession();
}

QQuickWindow* WindowContext::mainWindow() const
{
    return d->mainWindow.get();
}

void WindowContext::setMainSystemContext(SystemContext* context)
{
    if (d->mainSystemContext == context)
        return;

    d->mainSystemContext = context;
    emit mainSystemContextChanged();
}

SystemContext* WindowContext::mainSystemContext() const
{
    return d->mainSystemContext;
}

UiController* WindowContext::uiController() const
{
    return d->uiController.get();
}

QQuickWindow* WindowContext::window() const
{
    return d->mainWindow.get();
}

SessionManager* WindowContext::sessionManager() const
{
    return d->sessionManager.get();
}

OrganizationSessionManager* WindowContext::organizationSessionManager() const
{
    return d->organizationSessionManager.get();
}

RemoteLogManager* WindowContext::logManager() const
{
    return d->remoteLogManager.get();
}

QnMobileClientUriHandler* WindowContext::uriHandler() const
{
    return d->uriHandler.get();
}

InteractiveItemRegistry* WindowContext::interactiveItemRegistry() const
{
    return d->interactiveItemRegistry.get();
}

CloudActionHandler* WindowContext::cloudActionHandler() const
{
    return d->cloudActionHandler.get();
}

QnMobileClientUiController* WindowContext::deprecatedUiController() const
{
    return d->deprecatedUiController.get();
}

} // namespace nx::vms::client::mobile
