// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QCoreApplication>

class QUrl;
class QWidget;

namespace nx::vms::client::desktop {
namespace ui {
namespace messages {

class NX_VMS_CLIENT_DESKTOP_API ExternalLinks
{
    Q_DECLARE_TR_FUNCTIONS(ExternalLinks)
public:
    /** Links with "://" are opened by the OS, all others are handled by the application. */
    static bool isExternal(const QString& link);

    /**
     * Shows the link target in a non-blocking dialog, which closes on disconnect, and opens the
     * link outside of the application if the user confirms. Links that can't be opened are
     * ignored. The parent must belong to a window.
     */
    static void openWithConfirmation(QWidget* parent, const QString& link);

    /** Whether the OS can open the URL: it is valid and has a scheme. */
    static bool canBeOpened(const QUrl& url);

    /** The address shown to the user, which can't hide or fake the host. */
    static QString displayedAddress(const QUrl& url);
};

} // namespace messages
} // namespace ui
} // namespace nx::vms::client::desktop
