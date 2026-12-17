// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "chunk_provider_mock.h"

#include <QtQml/qqml.h>

namespace nx::vms::client::mobile::test {

ChunkProviderMock::ChunkProviderMock(QObject* parent): base_type(parent)
{
}

const QnTimePeriodList& ChunkProviderMock::periods(Qn::TimePeriodContent type) const
{
    return type == Qn::RecordingContent ? m_recordingPeriods : base_type::periods(type);
}

qint64 ChunkProviderMock::archiveStartMs() const
{
    return m_archiveStartMs;
}

void ChunkProviderMock::setArchiveStartMs(qint64 value)
{
    if (m_archiveStartMs == value)
        return;

    m_archiveStartMs = value;
    m_recordingPeriods = value >= 0
        ? QnTimePeriodList(QnTimePeriod(value, QnTimePeriod::kInfiniteDuration))
        : QnTimePeriodList();

    emit archiveStartMsChanged();
    emit periodsUpdated(Qn::RecordingContent);
    emit bottomBoundChanged();
    emit topBoundChanged();
}

void ChunkProviderMock::registerQmlType()
{
    qmlRegisterType<ChunkProviderMock>("Nx.Test", 1, 0, "ChunkProviderMock");
}

} // namespace nx::vms::client::mobile::test
