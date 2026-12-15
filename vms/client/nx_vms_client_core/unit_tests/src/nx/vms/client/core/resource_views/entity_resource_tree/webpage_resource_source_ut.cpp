// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <memory>
#include <optional>

#include <gtest/gtest.h>

#include <core/resource/media_server_resource.h>
#include <core/resource/resource_property_key.h>
#include <core/resource/webpage_resource.h>
#include <core/resource_management/resource_pool.h>
#include <core/resource_management/resource_properties.h>
#include <nx/reflect/string_conversion.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/resource_source/resource_sources/webpage_resource_source.h>
#include <nx/vms/client/core/resource_views/entity_resource_tree/webpage_resource_index.h>
#include <nx/vms/common/system_context.h>
#include <nx/vms/common/test_support/test_context.h>

namespace nx::vms::client::core::entity_resource_tree::test {

using nx::vms::api::WebPageSubtype;

class WebpageResourceSourceTest: public nx::vms::common::test::ContextBasedTest
{
protected:
    QnWebPageResourcePtr givenWebPage(WebPageSubtype subtype, const nx::Uuid& proxyId = {})
    {
        const auto webPage = addWebPage();
        webPage->setSubtype(subtype);
        webPage->setProxyId(proxyId);
        return webPage;
    }

    /** As in a real session, the subtype is known before the web page gets into the pool. */
    QnWebPageResourcePtr givenWebPageOutOfPool(
        WebPageSubtype subtype, const nx::Uuid& proxyId = {})
    {
        QnWebPageResourcePtr webPage(new QnWebPageResource());
        webPage->setIdUnsafe(nx::Uuid::createUuid());
        webPage->setProxyId(proxyId);
        systemContext()->resourcePropertyDictionary()->setValue(webPage->getId(),
            ResourcePropertyKey::WebPage::kSubtypeKey,
            QString::fromStdString(nx::reflect::toString(subtype)));
        return webPage;
    }

    /** Integrations are the web pages of the `clientApi` subtype. */
    void givenIntegrationsSource(bool includeProxied)
    {
        givenSource(WebPageSubtype::clientApi, includeProxied);
    }

    /** The changes made before this call are not reported. */
    void givenSource(const std::optional<WebPageSubtype>& subtype, bool includeProxied)
    {
        index = std::make_unique<WebPageResourceIndex>(systemContext()->resourcePool());
        source = std::make_unique<WebpageResourceSource>(index.get(), subtype, includeProxied);

        QObject::connect(source.get(),
            &AbstractResourceSource::resourceAdded,
            source.get(),
            [this](const QnResourcePtr& resource) { added.push_back(resource); });
        QObject::connect(source.get(),
            &AbstractResourceSource::resourceRemoved,
            source.get(),
            [this](const QnResourcePtr& resource) { removed.push_back(resource); });
    }

    QVector<QnResourcePtr> added;
    QVector<QnResourcePtr> removed;
    std::unique_ptr<WebPageResourceIndex> index;
    std::unique_ptr<WebpageResourceSource> source;
};

TEST_F(WebpageResourceSourceTest, localIntegrationIsRemovedWhenItBecomesWebPage)
{
    const auto webPage = givenWebPage(WebPageSubtype::clientApi);
    givenIntegrationsSource(/*includeProxied*/ false);

    webPage->setSubtype(WebPageSubtype::none);

    ASSERT_EQ(removed, QVector<QnResourcePtr>{webPage});
    ASSERT_TRUE(added.empty());
    ASSERT_TRUE(source->getResources().empty());
}

TEST_F(WebpageResourceSourceTest, subtypeChangeOfProxiedWebPageIsIgnoredWhenProxiedAreExcluded)
{
    const auto webPage = givenWebPage(WebPageSubtype::none, addServer()->getId());
    givenIntegrationsSource(/*includeProxied*/ false);

    webPage->setSubtype(WebPageSubtype::clientApi);

    ASSERT_TRUE(added.empty());
    ASSERT_TRUE(source->getResources().empty());

    webPage->setSubtype(WebPageSubtype::none);

    ASSERT_TRUE(removed.empty());
}

TEST_F(WebpageResourceSourceTest, proxiedWebPageIsAddedWhenItBecomesIntegration)
{
    const auto webPage = givenWebPage(WebPageSubtype::none, addServer()->getId());
    givenIntegrationsSource(/*includeProxied*/ true);

    webPage->setSubtype(WebPageSubtype::clientApi);

    ASSERT_EQ(added, QVector<QnResourcePtr>{webPage});
    ASSERT_TRUE(removed.empty());
    ASSERT_EQ(source->getResources(), QVector<QnResourcePtr>{webPage});
}

TEST_F(WebpageResourceSourceTest, webPageIsRemovedWhenItBecomesProxiedAndProxiedAreExcluded)
{
    const auto server = addServer();
    const auto webPage = givenWebPage(WebPageSubtype::none);
    givenSource(/*subtype*/ std::nullopt, /*includeProxied*/ false);

    webPage->setProxyId(server->getId());

    ASSERT_EQ(removed, QVector<QnResourcePtr>{webPage});
    ASSERT_TRUE(added.empty());
    ASSERT_TRUE(source->getResources().empty());
}

TEST_F(WebpageResourceSourceTest, webPageIsAddedWhenItIsNoLongerProxiedAndProxiedAreExcluded)
{
    const auto webPage = givenWebPage(WebPageSubtype::none, addServer()->getId());
    givenSource(/*subtype*/ std::nullopt, /*includeProxied*/ false);

    webPage->setProxyId({});

    ASSERT_EQ(added, QVector<QnResourcePtr>{webPage});
    ASSERT_TRUE(removed.empty());
    ASSERT_EQ(source->getResources(), QVector<QnResourcePtr>{webPage});
}

TEST_F(WebpageResourceSourceTest, proxiedIntegrationIsReportedWhenItIsAddedToPoolAndRemovedFromIt)
{
    givenIntegrationsSource(/*includeProxied*/ true);
    const auto webPage = givenWebPageOutOfPool(WebPageSubtype::clientApi, addServer()->getId());

    systemContext()->resourcePool()->addResource(webPage);

    ASSERT_EQ(added, QVector<QnResourcePtr>{webPage});
    ASSERT_EQ(source->getResources(), QVector<QnResourcePtr>{webPage});

    systemContext()->resourcePool()->removeResource(webPage);

    ASSERT_EQ(removed, QVector<QnResourcePtr>{webPage});
}

TEST_F(WebpageResourceSourceTest, webPageIsIgnoredWhenItIsAddedToPoolAndRemovedFromIt)
{
    givenIntegrationsSource(/*includeProxied*/ true);
    const auto webPage = givenWebPageOutOfPool(WebPageSubtype::none);

    systemContext()->resourcePool()->addResource(webPage);

    ASSERT_TRUE(added.empty());
    ASSERT_TRUE(source->getResources().empty());

    systemContext()->resourcePool()->removeResource(webPage);

    ASSERT_TRUE(removed.empty());
}

TEST_F(WebpageResourceSourceTest, subtypeChangeIsIgnoredWhenSourceHasNoSubtype)
{
    const auto webPage = givenWebPage(WebPageSubtype::none);
    givenSource(/*subtype*/ std::nullopt, /*includeProxied*/ true);

    webPage->setSubtype(WebPageSubtype::clientApi);

    ASSERT_TRUE(added.empty());
    ASSERT_EQ(source->getResources(), QVector<QnResourcePtr>{webPage});
}

} // namespace nx::vms::client::core::entity_resource_tree::test
