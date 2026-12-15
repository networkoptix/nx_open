// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "resource_media_layout.h"

#include <nx/media/config.h>
#include <nx/utils/log/log.h>

QnCustomResourceVideoLayout::QnCustomResourceVideoLayout(const QSize &size) :
    m_size(size)
{
    m_channels.resize(m_size.width() * m_size.height());
}

QnCustomResourceVideoLayoutPtr QnCustomResourceVideoLayout::fromString(const QString &value)
{
    QStringList params = value.split(QLatin1Char(';'));
    int width = 1;
    int height = 1;
    QStringList sensors;
    for (int i = 0; i < params.size(); ++i) {
        QStringList values = params[i].split(QLatin1Char('='));
        if (values.size() < 2)
            continue;

        if (values[0] == QLatin1String("width")) {
            width = values[1].toInt();
        } else if (values[0] == QLatin1String("height")) {
            height = values[1].toInt();
        } else if (values[0] == QLatin1String("sensors")) {
            sensors = values[1].split(QLatin1Char(','));
        }
    }

    // The value may come from a device or a user, and the server keeps objects per channel.
    if (width >= 1 && height >= 1 && width <= CL_MAX_CHANNELS && height <= CL_MAX_CHANNELS)
    {
        QnCustomResourceVideoLayoutPtr result(
            new QnCustomResourceVideoLayout(QSize(width, height)));
        for (int i = 0; i < sensors.size(); ++i)
            result->setChannel(i, sensors[i].toInt());
        if (result->channelCount() <= CL_MAX_CHANNELS)
            return result;
    }

    NX_WARNING(NX_SCOPE_TAG, "Invalid video layout, using a single channel: %1", value);
    return QnCustomResourceVideoLayoutPtr(new QnCustomResourceVideoLayout(QSize(1, 1)));
}

QString QnCustomResourceVideoLayout::toString() const
{
    QString result("width=%1;height=%2;sensors=%3");
    QString sensors;
    for (int i = 0; i < m_channels.size(); ++i)
    {
        if (i > 0)
            sensors += ',';
        sensors += QString::number(m_channels[i]);
    }
    return result.arg(m_size.width()).arg(m_size.height()).arg(sensors);
}

int QnCustomResourceVideoLayout::channelCount() const
{
    if (m_cachedChannelCount)
        return *m_cachedChannelCount;

    int count = 0;
    for (const auto& channel: m_channels)
    {
        if (channel >= 0)
            ++count;
    }

    m_cachedChannelCount = count;
    return count;
}

QSize QnCustomResourceVideoLayout::size() const
{
    return m_size;
}

void QnCustomResourceVideoLayout::setSize(const QSize &size)
{
    m_size = size;
    m_channels.resize(m_size.width() * m_size.height());
}

void QnCustomResourceVideoLayout::setChannel(int x, int y, int channel)
{
    setChannel(y * m_size.width() + x, channel);
}

void QnCustomResourceVideoLayout::setChannel(int index, int channel)
{
    m_cachedChannelCount = std::nullopt;
    if (index >= m_size.width() * m_size.height())
        return;
    m_channels[index] = channel;
}

QPoint QnCustomResourceVideoLayout::position(int channel) const
{
    for (int i = 0; i < m_size.width() * m_size.height(); ++i)
        if (m_channels[i] == channel)
            return QPoint(i % m_size.width(), i / m_size.width());

    return QPoint();
}

QVector<int> QnCustomResourceVideoLayout::getChannels() const
{
    return m_channels;
}

void QnCustomResourceVideoLayout::setChannels(const QVector<int>& value)
{
    m_channels = value;
}
