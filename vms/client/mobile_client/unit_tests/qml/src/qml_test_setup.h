// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <memory>

#include <QtCore/QObject>
#include <QtCore/QTemporaryDir>

#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/ui/interactive_item_registry.h>

class QQmlEngine;

namespace nx::vms::client::mobile::test {

/**
 * InteractiveItem attached type with a registry of its own. Replaces the one of the client, which
 * takes the registry from the window context: there is none in the unit tests mode.
 */
class InteractiveItemType: public QObject
{
    Q_OBJECT
    QML_ATTACHED(nx::vms::client::mobile::InteractiveItemAttached)

public:
    static InteractiveItemAttached* qmlAttachedProperties(QObject* object);
};

/** Slots are invoked by name from quick_test_main_with_setup(). */
class QmlTestSetup: public QObject
{
    Q_OBJECT

public slots:
    void applicationAvailable();
    void qmlEngineAvailable(QQmlEngine* engine);
    void cleanupTestCase();

private:
    QTemporaryDir m_settingsDir;
    std::unique_ptr<ApplicationContext> m_appContext;
    std::unique_ptr<InteractiveItemRegistry> m_interactiveItemRegistry;
};

} // namespace nx::vms::client::mobile::test
