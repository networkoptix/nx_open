// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <QtCore/QStringList>

#include <nx/vms/api/analytics/device_agent_active_setting_changed_response.h>
#include <nx/vms/api/analytics/device_agent_settings_response.h>
#include <nx/vms/common/resource/analytics_engine_resource.h>

#include <nx/fusion/model_functions.h>

#include "analytics_settings_test_fixture.h"

namespace nx::vms::client::desktop {
namespace test {

using namespace nx::vms::api::analytics; //< TODO: Remove lexical reduplication.
using namespace nx::vms::common;

DeviceAgentSettingsResponse deserializedResponse(QByteArray data)
{
    bool success = true;
    const auto result =  QJson::deserialized<DeviceAgentSettingsResponse>(data, {}, &success);
    NX_ASSERT(success);
    return result;
}

// Such reply may be sent by the server when device agent is actually offline.
static const auto kEmptyReply = deserializedResponse(R"json(
    {
        "analyzedStreamIndex": "primary",
        "settingsModel": {},
        "settingsValues": {}
    }
)json");

static const auto kData1Reply = deserializedResponse(R"json(
    {
        "analyzedStreamIndex": "primary",
        "settingsModel": {
            "items": [ { "name": "generateCars", "type": "CheckBox" } ],
            "type": "Settings"
        },
        "settingsValues": { "generateCars": true },
        "session": {
            "id": "{14eb242a-7ad7-4915-bfde-f681674db440}",
            "sequenceNumber": "1"
        }
    }
)json");

static const auto kData2Reply = deserializedResponse(R"json(
    {
        "analyzedStreamIndex": "primary",
        "settingsModel": {
            "items": [ { "name": "generatePersons", "type": "CheckBox" } ],
            "type": "Settings"
        },
        "settingsValues": { "generatePersons": false },
        "session": {
            "id": "{99a457f2-b469-411e-b3dc-f4fbd83b7381}",
            "sequenceNumber": "1"
        }
    }
)json");

class AnalyticsSettingsManagerTest: public AnalyticsSettingsTestFixture
{
    using base_type = AnalyticsSettingsTestFixture;

protected:
    virtual void SetUp() override
    {
        base_type::SetUp();
    }

    virtual void TearDown() override
    {
        m_notifier.reset();
        m_listener.reset();
        m_deviceAgentId.reset();
        base_type::TearDown();
    }

    core::DeviceAgentId deviceAgentId() const
    {
        return *m_deviceAgentId;
    }

    core::AnalyticsSettingsListenerPtr listener() const
    {
        return m_listener;
    }

    ListenerNotifier* notifier() const
    {
        return m_notifier.get();
    }

    void givenDeviceAgent()
    {
        auto camera = addCamera();
        auto engine = addEngine();
        m_deviceAgentId.reset(new core::DeviceAgentId{camera->getId(), engine->getId()});
        m_listener = manager()->getListener(deviceAgentId());
        m_notifier.reset(new ListenerNotifier(listener()));
    }

    // TODO: Actualize, since sequenceNumber has been removed
    DeviceAgentSettingsResponse givenDataOlderThan(const DeviceAgentSettingsResponse& other) const
    {
        DeviceAgentSettingsResponse data(other);
        return data;
    }

    // TODO: Actualize, since sequenceNumber has been removed
    DeviceAgentSettingsResponse givenDataNewerThan(const DeviceAgentSettingsResponse& other) const
    {
        DeviceAgentSettingsResponse data(other);
        data.settingsModel["newData"] = 42; // model has been updated
        return data;
    }

    void whenDataReceived(const DeviceAgentSettingsResponse& data)
    {
        m_serverInterfaceMock->sendReply(deviceAgentId(), data);
    }

    void whenReceivedTransactionUpdate(const DeviceAgentSettingsResponse& data)
    {
        m_manager->storeSettings(deviceAgentId(), data);
    }

    bool requestWasSent() const
    {
        return m_serverInterfaceMock->requestWasSent(deviceAgentId());
    }

private:
    QScopedPointer<core::DeviceAgentId> m_deviceAgentId;
    core::AnalyticsSettingsListenerPtr m_listener;
    QScopedPointer<ListenerNotifier> m_notifier;
};

/**
 * Validate VMS-17327: camera settings dialog did not get an update when a loaded model was empty.
 * Solution: add request status to a passed data, so dialog will know the status for sure.
 */
TEST_F(AnalyticsSettingsManagerTest, statusUpdateOnEmptyReply)
{
    givenDeviceAgent();
    // Check manager made a request here.
    EXPECT_TRUE(requestWasSent());

    // Check listener is still waiting.
    ASSERT_EQ(listener()->data().status, core::DeviceAgentData::Status::loading);

    // Emulate network response.
    whenDataReceived(kEmptyReply);

    // Check listener sent actual data notification.
    ASSERT_EQ(listener()->data().status, core::DeviceAgentData::Status::ok);
}

TEST_F(AnalyticsSettingsManagerTest, listenToExternalChanges)
{
    givenDeviceAgent();
    whenDataReceived(kData1Reply);
    EXPECT_FALSE(requestWasSent());

    manager()->refreshSettings(deviceAgentId());
    ASSERT_TRUE(m_serverInterfaceMock->requestWasSent(deviceAgentId()));

    // Emulate network response.
    whenDataReceived(kData2Reply);

    // Check consumer received actual data.
    ASSERT_EQ(QJson::serialized(notifier()->lastData.model),
        QJson::serialized(kData2Reply.settingsModel));
    ASSERT_EQ(QJson::serialized(notifier()->lastData.values),
        QJson::serialized(kData2Reply.settingsValues));
}

// Update actual values on applying changes.
TEST_F(AnalyticsSettingsManagerTest, immediateUpdateOnApplyChanges)
{
    givenDeviceAgent();
    whenDataReceived(kData1Reply);

    auto actualValues = kData1Reply.settingsValues;
    actualValues["generateCars"] = false;
    const auto actualModel = kData1Reply.settingsModel;
    manager()->applyChanges({{deviceAgentId(), {actualValues, actualModel}}});
    EXPECT_TRUE(requestWasSent());
    EXPECT_TRUE(manager()->isApplyingChanges(deviceAgentId().device));
    ASSERT_EQ(listener()->data().status, core::DeviceAgentData::Status::applying);
    ASSERT_EQ(QJson::serialized(listener()->data().values),
        QJson::serialized(actualValues));
    ASSERT_EQ(QJson::serialized(listener()->data().model),
        QJson::serialized(actualModel));

    whenReceivedTransactionUpdate(kData1Reply);
    EXPECT_TRUE(manager()->isApplyingChanges(deviceAgentId().device));
    whenDataReceived(kData1Reply);
    EXPECT_FALSE(manager()->isApplyingChanges(deviceAgentId().device));
}

TEST_F(AnalyticsSettingsManagerTest, applyingChangesIsScopedToCamera)
{
    using Error = core::AnalyticsSettingsManager::Error;
    givenDeviceAgent();
    whenDataReceived(kData1Reply);
    const auto first = deviceAgentId();
    const core::DeviceAgentId second{addCamera()->getId(), first.engine};
    const auto settings = qMakePair(kData1Reply.settingsValues, kData1Reply.settingsModel);

    EXPECT_EQ(manager()->applyChanges({{first, settings}}), Error::noError);
    EXPECT_TRUE(manager()->isApplyingChanges(first.device));
    EXPECT_FALSE(manager()->isApplyingChanges(second.device));
    EXPECT_EQ(manager()->applyChanges({{first, settings}}), Error::busy);
    EXPECT_EQ(manager()->applyChanges({{second, settings}}), Error::noError);
    EXPECT_TRUE(manager()->isApplyingChanges(second.device));

    m_serverInterfaceMock->sendReply(first, {}, /*success*/ false);
    EXPECT_EQ(listener()->data().status, core::DeviceAgentData::Status::failure);
    EXPECT_FALSE(manager()->isApplyingChanges(first.device));
    EXPECT_TRUE(manager()->isApplyingChanges(second.device));
    m_serverInterfaceMock->sendReply(second, kData1Reply);
    EXPECT_FALSE(manager()->isApplyingChanges(second.device));
}

TEST_F(AnalyticsSettingsManagerTest, supersededPreviewStillDeliversAction)
{
    givenDeviceAgent();
    whenDataReceived(kData1Reply);

    QList<QJsonObject> previews;
    QStringList messages;
    QObject observer;
    QObject::connect(listener().get(),
        &core::AnalyticsSettingsListener::previewDataReceived,
        &observer,
        [&](const core::DeviceAgentData& data) { previews.push_back(data.values); });
    QObject::connect(listener().get(),
        &core::AnalyticsSettingsListener::actionResultReceived,
        &observer,
        [&](const api::AnalyticsActionResult& result)
        { messages.push_back(result.messageToUser); });

    ASSERT_TRUE(manager()->activeSettingsChanged(deviceAgentId(), "first", {}, {}, {}));
    ASSERT_TRUE(manager()->activeSettingsChanged(deviceAgentId(), "second", {}, {}, {}));

    DeviceAgentActiveSettingChangedResponse first;
    first.settingsValues = {{"first", true}};
    first.messageToUser = "First action completed";
    m_serverInterfaceMock->sendActiveSettingsReply(first);
    EXPECT_TRUE(previews.empty());
    EXPECT_EQ(messages, (QStringList{first.messageToUser}));

    DeviceAgentActiveSettingChangedResponse second;
    second.settingsValues = {{"second", true}};
    second.messageToUser = "Second action completed";
    m_serverInterfaceMock->sendActiveSettingsReply(second);
    EXPECT_EQ(previews, (QList<QJsonObject>{second.settingsValues}));
    EXPECT_EQ(messages, (QStringList{first.messageToUser, second.messageToUser}));
}

// Explicit refresh must be handled
TEST_F(AnalyticsSettingsManagerTest, explicitRefreshCall)
{
    givenDeviceAgent();
    whenDataReceived(kData1Reply);

    manager()->refreshSettings(deviceAgentId());
    ASSERT_EQ(listener()->data().status, core::DeviceAgentData::Status::loading);
    whenDataReceived(kData1Reply);
    ASSERT_EQ(listener()->data().status, core::DeviceAgentData::Status::ok);
}

// Refresh race: request before newer data was received.
TEST_F(AnalyticsSettingsManagerTest, refreshCallRace)
{
    givenDeviceAgent();
    whenDataReceived(kData1Reply);

    manager()->refreshSettings(deviceAgentId());
    ASSERT_TRUE(listener()->data().status == core::DeviceAgentData::Status::loading);

    const auto newerData = givenDataNewerThan(kData1Reply);
    whenReceivedTransactionUpdate(newerData);

    ASSERT_TRUE(listener()->data().status == core::DeviceAgentData::Status::ok);

    whenDataReceived(kData1Reply);
    ASSERT_TRUE(listener()->data().status == core::DeviceAgentData::Status::ok);
}

TEST_F(AnalyticsSettingsManagerTest, checkSequenceNumber)
{
    givenDeviceAgent();
    whenDataReceived(kData1Reply);

    const auto olderData = givenDataOlderThan(kData1Reply);
    whenReceivedTransactionUpdate(olderData);

    const auto newerData = givenDataNewerThan(kData1Reply);
    whenReceivedTransactionUpdate(newerData);
}

} // namespace test
} // namespace nx::vms::client::desktop
