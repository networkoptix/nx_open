// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <QtCore/QStringList>
#include <QtCore/QUrl>

#include <nx/vms/client/desktop/ui/messages/external_link_messages.h>

namespace nx::vms::client::desktop {
namespace test {

using ui::messages::ExternalLinks;

TEST(ExternalLinksTest, linksWithSchemeSeparatorAreExternal)
{
    const QStringList links{
        "https://example.com/",
        "file:///tmp/clip.txt",
        "rtsp://192.168.0.10/stream",
        "ms-msdt://whatever",
    };

    for (const auto& link: links)
        EXPECT_TRUE(ExternalLinks::isExternal(link)) << link.toStdString();
}

TEST(ExternalLinksTest, otherLinksAreHandledByApplication)
{
    const QStringList links{
        "#settings",
        "settings",
        "mailto:user@example.com",
        "tel:+14155550123",
        "file:C:/clip.txt",
    };

    for (const auto& link: links)
        EXPECT_FALSE(ExternalLinks::isExternal(link)) << link.toStdString();
}

TEST(ExternalLinksTest, invalidAndSchemelessUrlsCannotBeOpened)
{
    EXPECT_TRUE(ExternalLinks::canBeOpened(QUrl("https://example.com/")));
    EXPECT_TRUE(ExternalLinks::canBeOpened(QUrl("file:///tmp/clip.txt")));

    const QStringList links{
        "https://bad host.example/",
        "https://example.com:70000/",
        " https://example.com/",
        "foo?u=https://example.com/",
    };

    for (const auto& link: links)
        EXPECT_FALSE(ExternalLinks::canBeOpened(QUrl(link))) << link.toStdString();
}

TEST(ExternalLinksTest, displayedAddressDropsUserInfo)
{
    EXPECT_EQ(
        ExternalLinks::displayedAddress(QUrl("https://trusted.example.com%20%20@evil.example/")),
        "https://evil.example/");

    // Set separately, as the secrets leak check rejects credentials in URL literals.
    QUrl withPassword("https://evil.example/clip");
    withPassword.setUserInfo("user:pass");
    EXPECT_EQ(ExternalLinks::displayedAddress(withPassword), "https://evil.example/clip");
}

TEST(ExternalLinksTest, displayedAddressKeepsHostInPunycode)
{
    EXPECT_EQ(ExternalLinks::displayedAddress(QUrl("https://xn--80ak6aa92e.com/")),
        "https://xn--80ak6aa92e.com/");

    const QUrl unicodeHost(QString::fromUtf16(u"https://\u0430\u0440\u0440\u04cf\u0435.com/"));
    EXPECT_EQ(ExternalLinks::displayedAddress(unicodeHost), "https://xn--80ak6aa92e.com/");
}

TEST(ExternalLinksTest, displayedAddressKeepsNonAsciiPercentEncoded)
{
    EXPECT_EQ(ExternalLinks::displayedAddress(QUrl("https://example.com/%E2%80%AEtxt.exe")),
        "https://example.com/%E2%80%AEtxt.exe");

    const QUrl rawBidi(QString::fromUtf16(u"https://example.com/\u202Etxt.exe"));
    EXPECT_EQ(ExternalLinks::displayedAddress(rawBidi), "https://example.com/%E2%80%AEtxt.exe");

    EXPECT_EQ(ExternalLinks::displayedAddress(QUrl("https://example.com/clip?q=%D0%B6")),
        "https://example.com/clip?q=%D0%B6");
}

TEST(ExternalLinksTest, displayedAddressKeepsPlainUrlsReadable)
{
    EXPECT_EQ(ExternalLinks::displayedAddress(QUrl("https://example.com/clips/1.mp4")),
        "https://example.com/clips/1.mp4");
    EXPECT_EQ(ExternalLinks::displayedAddress(QUrl("file:///tmp/My%20Clip.txt")),
        "file:///tmp/My Clip.txt");
}

} // namespace test
} // namespace nx::vms::client::desktop
