// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/vms/client/core/media/chunk_provider.h>
#include <recording/time_period_list.h>

namespace nx::vms::client::mobile::test {

/**
 * A chunk provider with the archive set by a test instead of loaded for a camera: the recorded
 * time periods are one in-progress period from `archiveStartMs`, or none. What derives from them,
 * as `bottomBound`, is computed as by the real provider.
 */
class ChunkProviderMock: public core::ChunkProvider
{
    Q_OBJECT
    using base_type = core::ChunkProvider;

    /** The start of the archive, which is being recorded since then; -1 if there is no archive. */
    Q_PROPERTY(qint64 archiveStartMs READ archiveStartMs WRITE setArchiveStartMs NOTIFY
            archiveStartMsChanged)

public:
    explicit ChunkProviderMock(QObject* parent = nullptr);

    virtual const QnTimePeriodList& periods(Qn::TimePeriodContent type) const override;

    qint64 archiveStartMs() const;
    void setArchiveStartMs(qint64 value);

    static void registerQmlType();

signals:
    void archiveStartMsChanged();

private:
    qint64 m_archiveStartMs = -1;
    QnTimePeriodList m_recordingPeriods;
};

} // namespace nx::vms::client::mobile::test
