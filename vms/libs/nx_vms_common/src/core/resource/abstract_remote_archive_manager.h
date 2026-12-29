// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <limits>
#include <vector>

#include <stdint.h>

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include <nx/reflect/enum_string_conversion.h>
#include <nx/streaming/abstract_archive_delegate.h>
#include <recording/time_period_list.h>

namespace nx {
namespace core {
namespace resource {

using BufferType = QByteArray;
using OverlappedId = int;

enum RemoteArchiveCapability
{
    NoCapabilities = 0,
    RemoveChunkCapability = 1,
    RandomAccessChunkCapability = 1 << 1
};

Q_DECLARE_FLAGS(RemoteArchiveCapabilities, RemoteArchiveCapability)
Q_DECLARE_OPERATORS_FOR_FLAGS(RemoteArchiveCapabilities)

/**
 * Represents chunk in remote device archive.
 */
struct RemoteArchiveChunk
{
    QString id;
    int64_t startTimeMs = 0;
    int64_t durationMs = 0;
    OverlappedId overlappedId = 0; //< Is needed for some Device drivers.

    // True once the provider has chosen a file origin, including a confirmed filename fallback.
    bool hasResolvedFileTime = false;

    RemoteArchiveChunk() = default;
    RemoteArchiveChunk(
        QString id,
        int64_t startTime,
        int64_t duration,
        int overlappedId = 0)
        :
        id(id),
        startTimeMs(startTime),
        durationMs(duration),
        overlappedId(overlappedId)
    {
    }

    RemoteArchiveChunk(const RemoteArchiveChunk& other) = default;
    virtual ~RemoteArchiveChunk() = default;

    bool operator==(const RemoteArchiveChunk&) const = default;

    int64_t endTimeMs() const
    {
        return startTimeMs + durationMs;
    };
};

/**
 * Some general remote archive synchronization settings.
 */
struct RemoteArchiveSynchronizationSettings
{
    std::optional<std::chrono::milliseconds> waitBeforeSync;
    std::optional<std::chrono::milliseconds> waitBetweenChunks;
    int syncCyclesNumber{1};
    // With positive fileTimeTolerance, allow this long for new files to appear in the index.
    std::chrono::milliseconds fileFinalizationDelay{0};
    // File providers can refine the time bounds at download. Search this far outside the index.
    std::chrono::milliseconds fileTimeTolerance{0};
};

using RemoteChunks = std::vector<RemoteArchiveChunk>;
using RemoteChunkPeriods = std::vector<std::pair<QnTimePeriod, RemoteArchiveChunk>>;
using OverlappedRemoteChunks = std::map<OverlappedId, RemoteChunks>;
using OverlappedTimePeriods = std::map<OverlappedId, QnTimePeriodList>;

struct RemoteArchiveListing
{
    OverlappedRemoteChunks chunks;

    // A partial listing can supply recordings, but cannot establish that other footage is absent.
    bool complete = true;
};

/**
 * Allows to control archive on remote device (e.g. on camera SD card).
 */
class AbstractRemoteArchiveManager
{
public:

    virtual ~AbstractRemoteArchiveManager() {};

    /**
     * Lists all entries on remote device that satisfies the given conditions.
     *
     * @param outArchiveEntries Available recordings and whether the listing was complete.
     *
     * @param periodsOfInterest List of time periods for which the entries should be fetched.
     * If empty, all entries should be fetched.
     *
     * @return True for a usable listing, including an empty or partial one. False requests a
     * retry.
     */
    virtual bool listAvailableArchiveEntries(RemoteArchiveListing* outArchiveEntries,
        const QnTimePeriodList& periodsOfInterest = {}) = 0;

    /**
     * Downloads specified entry content. Is used only if FullChunkCapability is present.
     * @return True if the whole entry has been successfully fetched to the buffer, false otherwise.
     */
    virtual bool fetchArchiveEntry(const QString& entryId, BufferType* outBuffer) = 0;

    /** File providers may return more precise media bounds after reading the file. */
    virtual bool fetchArchiveChunk(RemoteArchiveChunk& chunk, BufferType* outBuffer)
    {
        return fetchArchiveEntry(chunk.id, outBuffer);
    }

    /*
     * @return Archive delegate. Delegate is used only if StreamChunkCapability is present.
     */
    virtual std::unique_ptr<QnAbstractArchiveDelegate> archiveDelegate(
        const RemoteArchiveChunk& chunk) = 0;

    /**
     * Removes the specified entry from the device.
     * @return True if entry has been successfully deleted from the device, false otherwise.
     */
    virtual bool removeArchiveEntries(const std::vector<QString>& entryIds) = 0;

    /*
     * @return Remote archive capabilities.
     */
    virtual RemoteArchiveCapabilities capabilities() const = 0;

    /*
     * @return general synchronization settings.
     */
    virtual RemoteArchiveSynchronizationSettings settings() const = 0;

    /*
     * Is called before remote archive synchronization.
     */
    virtual void beforeSynchronization() = 0;

    /*
     * Is called after remote archive synchronization.
     */
    virtual void afterSynchronization(bool isSynchronizationSuccessful) = 0;
};

} // namespace resource
} // namespace core
} // namespace nx
