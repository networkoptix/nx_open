// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QObject>
#include <QtCore/QStringList>

namespace nx {
namespace client {
namespace mobile {
namespace utils {

class DeveloperSettingsHelper: public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString logLevel READ logLevel WRITE setLogLevel NOTIFY logLevelChanged)
    Q_PROPERTY(QStringList logLevels READ logLevels CONSTANT)

public:
    explicit DeveloperSettingsHelper(QObject* parent = nullptr);

    QString logLevel() const;
    void setLogLevel(QString logLevel);

    /** The names of the levels which can be chosen as the log level. */
    QStringList logLevels() const;

signals:
    void logLevelChanged();
};

} // namespace utils
} // namespace mobile
} // namespace client
} // namespace nx
