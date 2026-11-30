// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "external_link_messages.h"

#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>

#include <nx/network/http/http_types.h>
#include <nx/utils/log/log.h>
#include <nx/vms/client/core/skin/color_theme.h>
#include <nx/vms/client/desktop/common/widgets/text_edit_label.h>
#include <nx/vms/client/desktop/skin/font_config.h>
#include <ui/common/palette.h>
#include <ui/dialogs/common/dialog.h>
#include <ui/dialogs/common/message_box.h>
#include <ui/dialogs/common/session_aware_dialog.h>

namespace nx::vms::client::desktop {
namespace ui {
namespace messages {

namespace {

static constexpr int kAddressPadding = 10;
static constexpr int kMaximumAddressHeight = 180;

QWidget* createAddressField(const QString& address, QWidget* parent)
{
    auto field = new TextEditLabel(parent);
    field->setFont(fontConfig()->font("messageBoxDescription"));
    setPaletteColor(field, QPalette::Base, core::colorTheme()->color("dark6"));
    field->document()->setDocumentMargin(kAddressPadding);
    field->setWordWrapMode(QTextOption::WrapAnywhere);
    field->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    field->setFocusPolicy(Qt::ClickFocus);
    field->viewport()->setCursor(Qt::IBeamCursor);
    field->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    field->setMaximumHeight(kMaximumAddressHeight);
    field->setPlainText(address);
    return field;
}

// Same look as QnMessageBox informative text.
QLabel* createDescriptionLabel(const QString& text, QWidget* parent)
{
    auto label = new QLabel(text, parent);
    label->setFont(fontConfig()->font("messageBoxDescription"));
    setPaletteColor(label, QPalette::Light, core::colorTheme()->color("light16"));
    label->setForegroundRole(QPalette::Light);
    label->setWordWrap(true);
    return label;
}

} // namespace

bool ExternalLinks::isExternal(const QString& link)
{
    return link.contains("://");
}

bool ExternalLinks::canBeOpened(const QUrl& url)
{
    return url.isValid() && !url.isRelative();
}

QString ExternalLinks::displayedAddress(const QUrl& url)
{
    // No user info, which can push the host out of view, and no Unicode, which can fake it.
    return url.toString(QUrl::RemoveUserInfo | QUrl::EncodeUnicode);
}

void ExternalLinks::openWithConfirmation(QWidget* parent, const QString& link)
{
    const QUrl url(link);
    if (!canBeOpened(url))
    {
        NX_WARNING(NX_SCOPE_TAG, "Ignoring link that can't be opened: %1", url.toDisplayString());
        return;
    }

    const bool webLink = nx::network::http::isUrlScheme(url.scheme());

    const auto messageBox = createSelfDestructingDialog<QnSessionAwareMessageBox>(parent);
    messageBox->setIcon(QnMessageBoxIcon::Question);

    QString warning;
    if (webLink)
    {
        messageBox->setText(tr("Open external link?"));
        messageBox->setInformativeText(tr("This link will open in your web browser:"));
        warning = tr("Make sure you trust this link before continuing.");
    }
    else
    {
        messageBox->setText(tr("Open this link?"));
        messageBox->setInformativeText(
            tr("This link will open the following location outside of the application:"));
        warning =
            tr("Links like this can open files or programs on your computer and may be "
               "harmful. Open it only if you recognize this location.");
    }

    messageBox->addCustomWidget(createAddressField(displayedAddress(url), messageBox));
    messageBox->addCustomWidget(createDescriptionLabel(warning, messageBox));

    const auto openButton = messageBox->addButton(webLink ? tr("Open Link") : tr("Open Anyway"),
        QDialogButtonBox::AcceptRole,
        Qn::ButtonAccent::Warning);

    messageBox->setStandardButtons({QDialogButtonBox::Cancel});
    const auto cancelButton = messageBox->button(QDialogButtonBox::Cancel);
    cancelButton->setDefault(true);
    cancelButton->setFocus();

    QObject::connect(messageBox,
        &QDialog::finished,
        messageBox,
        [messageBox, openButton, url]()
        {
            if (messageBox->clickedButton() == openButton)
                QDesktopServices::openUrl(url);
        });

    messageBox->show();
}

} // namespace messages
} // namespace ui
} // namespace nx::vms::client::desktop
