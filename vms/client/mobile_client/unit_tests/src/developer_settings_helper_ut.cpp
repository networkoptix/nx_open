// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <QtCore/QSettings>

#include <mobile_client/mobile_client_settings.h>
#include <nx/utils/log/log.h>
#include <nx/utils/log/log_writers.h>
#include <nx/utils/log/logger_collection.h>
#include <nx/vms/client/mobile/test_support/test_context.h>
#include <utils/developer_settings_helper.h>

namespace nx::client::mobile::utils::test {

using nx::vms::client::mobile::test::ApplicationContextBasedTest;

class DeveloperSettingsHelperTest: public ApplicationContextBasedTest
{
protected:
    virtual void SetUp() override
    {
        // The main logger of the unit tests has no loggers inside, so it keeps no level.
        nx::log::LoggerCollection::instance()->setMainLogger(std::make_shared<nx::log::Logger>(
            std::set<nx::log::Filter>(),
            m_initialLogger->defaultLevel(),
            std::make_unique<nx::log::NullDevice>()));
    }

    virtual void TearDown() override
    {
        nx::log::LoggerCollection::instance()->setMainLogger(m_initialLogger);

        // The helper changes the stored setting.
        qnSettings->setLogLevel(m_initialStoredLevel);

        // The helper saves all the settings: the store must not keep the values of this run.
        QSettings store;
        for (const QString& key: store.allKeys())
        {
            if (!m_initialStoredKeys.contains(key))
                store.remove(key);
        }

        ApplicationContextBasedTest::TearDown();
    }

    const std::shared_ptr<nx::log::AbstractLogger> m_initialLogger = nx::log::mainLogger();
    const QString m_initialStoredLevel = qnSettings->logLevel();
    const QStringList m_initialStoredKeys = QSettings().allKeys();
};

TEST_F(DeveloperSettingsHelperTest, everyListedLogLevelCanBeSet)
{
    DeveloperSettingsHelper helper;

    const QStringList levels = helper.logLevels();
    ASSERT_FALSE(levels.isEmpty());

    for (const QString& level: levels)
    {
        helper.setLogLevel(level);
        EXPECT_EQ(level, helper.logLevel());
    }
}

TEST_F(DeveloperSettingsHelperTest, serviceLevelsAreNotListed)
{
    const QStringList levels = DeveloperSettingsHelper().logLevels();

    EXPECT_FALSE(levels.contains(nx::log::toString(nx::log::Level::undefined)));
    EXPECT_FALSE(levels.contains(nx::log::toString(nx::log::Level::notConfigured)));
}

} // namespace nx::client::mobile::utils::test
