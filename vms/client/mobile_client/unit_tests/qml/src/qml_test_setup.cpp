// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "qml_test_setup.h"

#include <QtCore/QSettings>
#include <QtGui/QFont>
#include <QtGui/QGuiApplication>
#include <QtGui/QStyleHints>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlEngine>
#include <QtQml/qqml.h>
#include <QtQuick/QQuickItem>

#include <mobile_client/mobile_client_settings.h>
#include <mobile_client/mobile_client_startup_parameters.h>
#include <nx/utils/log/assert.h>
#include <nx/vms/client/core/skin/skin_image_provider.h>
#include <nx/vms/client/core/utils/font_loader.h>
#include <nx/vms/client/mobile/mobile_client_meta_types.h>
#include <nx/vms/client/mobile/window_context.h>

#include "chunk_provider_mock.h"
#include "organizations_model_mock.h"
#include "test_utils.h"

namespace nx::vms::client::mobile::test {

namespace {

InteractiveItemRegistry* interactiveItemRegistry = nullptr;

/** Makes a mock from the Nx.Test module available in QML as a context property. */
void addMock(QQmlEngine* engine, const QString& propertyName, const char* typeName)
{
    // Loaded from the module, since QML_IMPORT_PATH may override the resources.
    QQmlComponent component(engine);
    component.loadFromModule("Nx.Test", typeName);
    const auto mock = component.create();
    if (!NX_ASSERT(mock, component.errorString()))
        return;

    mock->setParent(engine);
    engine->rootContext()->setContextProperty(propertyName, mock);
}

} // namespace

InteractiveItemAttached* InteractiveItemType::qmlAttachedProperties(QObject* object)
{
    const auto item = qobject_cast<QQuickItem*>(object);
    if (!NX_ASSERT(item && interactiveItemRegistry))
        return nullptr;

    return new InteractiveItemAttached(interactiveItemRegistry, item);
}

void QmlTestSetup::applicationAvailable()
{
    // Keep the settings in a temporary directory, since the default one persists between runs.
    NX_ASSERT(m_settingsDir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());

    QnMobileClientStartupParameters startupParams;
    std::unique_ptr<QnMobileClientSettings> settings(new QnMobileClientSettings());

    m_appContext = std::make_unique<ApplicationContext>(
        startupParams, std::move(settings), core::ApplicationContext::Mode::unitTests);

    m_interactiveItemRegistry = std::make_unique<InteractiveItemRegistry>();
    interactiveItemRegistry = m_interactiveItemRegistry.get();

    initializeQmlTypes();
    TestUtils::registerQmlType();
    ChunkProviderMock::registerQmlType();
    OrganizationsModelMock::registerQmlType();

    // Registered after the types of the client: of two types with the same name and version QML
    // takes the one registered last.
    qmlRegisterUncreatableType<InteractiveItemType>("nx.vms.client.mobile",
        1,
        0,
        "InteractiveItem",
        "InteractiveItem is not a creatable type");

    qRegisterMetaType<WindowContext*>();

    core::FontLoader::loadFonts(":/fonts");
    QGuiApplication::setFont(QFont("Roboto"));

    // Keep the tests of a long press from waiting for the default interval.
    QGuiApplication::styleHints()->setMousePressAndHoldInterval(50);
}

void QmlTestSetup::qmlEngineAvailable(QQmlEngine* engine)
{
    // Adds the resources last, so the modules from QML_IMPORT_PATH take precedence.
    engine->setImportPathList(engine->importPathList() << "qrc:///qml");
    engine->addImageProvider("skin", new core::SkinImageProvider());
    engine->rootContext()->setContextProperty("appContext", m_appContext.get());

    addMock(engine, "windowContext", "WindowContextMock");
    addMock(engine, "mainWindow", "MainWindowMock");
    addMock(engine, "cloudUserProfileWatcher", "CloudUserProfileWatcherMock");
}

void QmlTestSetup::cleanupTestCase()
{
    interactiveItemRegistry = nullptr;
    m_interactiveItemRegistry.reset();
    m_appContext.reset();
}

} // namespace nx::vms::client::mobile::test
