// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <QtCore/QRegularExpression>

#include <nx/vms/client/mobile/push_notification/push_notification_model.h>

namespace nx::vms::client::mobile::test {

namespace {

PushNotification notification(
    const std::string& id, const std::string& cloudSystemId, bool isRead = false)
{
    return {.id = id, .title = "Title " + id, .cloudSystemId = cloudSystemId, .isRead = isRead};
}

} // namespace

class PushNotificationFilterModelTest: public ::testing::Test
{
protected:
    PushNotificationFilterModelTest()
    {
        sourceModel.setNotifications({
            notification("1", "siteA"),
            notification("2", "siteB", /*isRead*/ true),
            notification("3", "siteC"),
            notification("4", "siteA", /*isRead*/ true),
        });

        model.setSourceModel(&sourceModel);

        // Builds the mapping, as a view does, so the tests check its update.
        model.rowCount();
    }

    QStringList visibleIds() const
    {
        QStringList result;
        for (int row = 0; row < model.rowCount(); ++row)
            result << model.index(row, 0).data(PushNotificationModel::IdRole).toString();

        return result;
    }

protected:
    PushNotificationModel sourceModel;
    PushNotificationFilterModel model;
};

TEST_F(PushNotificationFilterModelTest, emptySitesAcceptAll)
{
    EXPECT_EQ(visibleIds(), QStringList({"1", "2", "3", "4"}));
}

TEST_F(PushNotificationFilterModelTest, oneSite)
{
    model.setCloudSystemIds({"siteA"});
    EXPECT_EQ(visibleIds(), QStringList({"1", "4"}));
}

TEST_F(PushNotificationFilterModelTest, severalSites)
{
    model.setCloudSystemIds({"siteA", "siteC"});
    EXPECT_EQ(visibleIds(), QStringList({"1", "3", "4"}));
}

TEST_F(PushNotificationFilterModelTest, unknownSite)
{
    model.setCloudSystemIds({"siteX"});
    EXPECT_EQ(visibleIds(), QStringList());
}

TEST_F(PushNotificationFilterModelTest, sitesAreReset)
{
    model.setCloudSystemIds({"siteA"});
    model.setCloudSystemIds({});
    EXPECT_EQ(visibleIds(), QStringList({"1", "2", "3", "4"}));
}

TEST_F(PushNotificationFilterModelTest, sitesAreChanged)
{
    model.setCloudSystemIds({"siteA"});
    EXPECT_EQ(visibleIds(), QStringList({"1", "4"}));

    model.setCloudSystemIds({"siteB"});
    EXPECT_EQ(visibleIds(), QStringList({"2"}));

    model.setCloudSystemIds({});
    EXPECT_EQ(visibleIds(), QStringList({"1", "2", "3", "4"}));
}

TEST_F(PushNotificationFilterModelTest, sitesAndStatus)
{
    model.setCloudSystemIds({"siteA", "siteB"});
    model.setFilter(PushNotificationFilterModel::Unviewed);
    EXPECT_EQ(visibleIds(), QStringList({"1"}));
}

TEST_F(PushNotificationFilterModelTest, sitesAndText)
{
    model.setCloudSystemIds({"siteA", "siteB"});
    model.setFilterRegularExpression(QRegularExpression("Title [34]"));
    EXPECT_EQ(visibleIds(), QStringList({"4"}));
}

TEST_F(PushNotificationFilterModelTest, filterExceptionIdDoesNotBypassSites)
{
    model.setFilter(PushNotificationFilterModel::Unviewed);
    model.setFilterExceptionId("2");
    model.setCloudSystemIds({"siteA"});
    EXPECT_EQ(visibleIds(), QStringList({"1"}));
}

TEST_F(PushNotificationFilterModelTest, cloudSystemIdsChanged)
{
    int count = 0;
    QObject::connect(
        &model, &PushNotificationFilterModel::cloudSystemIdsChanged, [&count]() { ++count; });

    model.setCloudSystemIds({"siteA"});
    EXPECT_EQ(count, 1);

    model.setCloudSystemIds({"siteA"});
    EXPECT_EQ(count, 1);
}

} // namespace nx::vms::client::mobile::test
