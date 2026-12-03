// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "day_hours_model.h"

#include <chrono>
#include <functional>

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtQml/QtQml>

#include <nx/reflect/enum_instrument.h>
#include <nx/utils/log/assert.h>
#include <nx/vms/client/core/media/abstract_time_period_storage.h>
#include <recording/time_period_list.h>

#include "calendar_utils.h"

using namespace std::chrono;

namespace nx::vms::client::core {

namespace {

constexpr int kHoursPerDay = 24;

NX_REFLECTION_ENUM_CLASS(PeriodStorageType, currentCamera, allCameras, count)

int roleForPeriodStorageType(PeriodStorageType type)
{
    switch (type)
    {
        case PeriodStorageType::currentCamera:
            return DayHoursModel::HasArchiveRole;
        case PeriodStorageType::allCameras:
            return DayHoursModel::AnyCameraHasArchiveRole;
        default:
            NX_ASSERT(false, "Invalid period store type requested %1", type);
            return -1;
    }
}

} // namespace

//-------------------------------------------------------------------------------------------------

struct DayHoursModel::Private
{
    Private(DayHoursModel* owner);
    void resetModelData();
    void updateArchiveInfo(PeriodStorageType type);
    void setPeriodStorage(AbstractTimePeriodStorage* store, PeriodStorageType type);

    DayHoursModel* const q;

    bool amPmTime = true;
    QDate date;
    QTimeZone timeZone{QTimeZone::LocalTime};
    bool hourHasArchive[(int) PeriodStorageType::count][kHoursPerDay];

    Qn::TimePeriodContent timePeriodType = Qn::RecordingContent;
    AbstractTimePeriodStorage* periodStorage[(int) PeriodStorageType::count]{nullptr, nullptr};
    bool populated = false;
};

DayHoursModel::Private::Private(DayHoursModel* owner):
    q(owner)
{
}

void DayHoursModel::Private::resetModelData()
{
    q->beginResetModel();
    updateArchiveInfo(PeriodStorageType::currentCamera);
    updateArchiveInfo(PeriodStorageType::allCameras);
    q->endResetModel();
}

void DayHoursModel::Private::updateArchiveInfo(PeriodStorageType type)
{
    const auto store = periodStorage[(int) type];

    const QnTimePeriodList timePeriods =
        store ? store->periods(timePeriodType) : QnTimePeriodList();

    const auto startDateTime = date.startOfDay(timeZone);
    const auto endDateTime = date.addDays(1).startOfDay(timeZone);
    const qint64 startPosition = startDateTime.toMSecsSinceEpoch();
    const auto dateHours = duration_cast<hours>(endDateTime - startDateTime).count();

    const QBitArray archivePresence = calendar_utils::buildArchivePresence(
        timePeriods,
        milliseconds(startPosition),
        dateHours,
        [](milliseconds timestamp) -> milliseconds { return timestamp + 1h; });

    auto archiveSorage = hourHasArchive[(int) type];
    std::fill(archiveSorage, archiveSorage + kHoursPerDay, false);
    for (int i = 0; i < dateHours; ++i)
    {
        const auto dateTime = startDateTime.addDuration(i * 1h);
        if (!dateTime.isValid())
            continue;

        archiveSorage[dateTime.time().hour()] |= archivePresence[i];
    }
}

void DayHoursModel::Private::setPeriodStorage(
    AbstractTimePeriodStorage* store, PeriodStorageType type)
{
    const auto currentStore = periodStorage[(int) type];

    if (currentStore == store)
        return;

    if (currentStore)
        currentStore->disconnect(q);

    periodStorage[(int) type] = store;

    const auto updateArchiveInfoInternal =
        [this, type](Qn::TimePeriodContent contentType)
        {
            if (contentType != timePeriodType)
                return;

            updateArchiveInfo(type);
            emit q->dataChanged(
                q->index(0), q->index(q->rowCount() - 1), {roleForPeriodStorageType(type)});
        };

    if (store)
    {
        QObject::connect(
            store, &AbstractTimePeriodStorage::periodsUpdated, q, updateArchiveInfoInternal);
    }

    updateArchiveInfoInternal(timePeriodType);

    if (type == PeriodStorageType::allCameras)
        emit q->allCamerasPeriodStorageChanged();
    else
        emit q->periodStorageChanged();
}

//-------------------------------------------------------------------------------------------------

DayHoursModel::DayHoursModel(QObject* parent):
    QAbstractListModel(parent),
    d(new Private(this))
{
    d->resetModelData();
}

DayHoursModel::~DayHoursModel()
{
}

bool DayHoursModel::amPmTime() const
{
    return d->amPmTime;
}

void DayHoursModel::setAmPmTime(bool amPmTime)
{
    if (d->amPmTime == amPmTime)
        return;

    d->amPmTime = amPmTime;
    emit amPmTimeChanged();
}

QDate DayHoursModel::date() const
{
    return d->date;
}

void DayHoursModel::setDate(const QDate& date)
{
    if (d->date == date)
        return;

    d->date = date;
    emit dateChanged();
    emit dayRangeChanged();

    d->resetModelData();
}

Qn::TimePeriodContent DayHoursModel::timePeriodType() const
{
    return d->timePeriodType;
}

void DayHoursModel::setTimePeriodType(Qn::TimePeriodContent type)
{
    if (d->timePeriodType == type)
        return;

    d->timePeriodType = type;
    emit timePeriodTypeChanged();

    d->resetModelData();
}

AbstractTimePeriodStorage* DayHoursModel::periodStorage() const
{
    return d->periodStorage[(int) PeriodStorageType::currentCamera];
}

void DayHoursModel::setPeriodStorage(AbstractTimePeriodStorage* store)
{
    d->setPeriodStorage(store, PeriodStorageType::currentCamera);
}

AbstractTimePeriodStorage* DayHoursModel::allCamerasPeriodStorage() const
{
    return d->periodStorage[(int) PeriodStorageType::allCameras];
}

void DayHoursModel::setAllCamerasPeriodStorage(AbstractTimePeriodStorage* store)
{
    d->setPeriodStorage(store, PeriodStorageType::allCameras);
}

QTimeZone DayHoursModel::timeZone() const
{
    return d->timeZone;
}

void DayHoursModel::setTimeZone(QTimeZone value)
{
    if (d->timeZone == value)
        return;

    d->timeZone = value;
    emit timeZoneChanged();
    emit dayRangeChanged();

    d->resetModelData();
}

QnTimePeriod DayHoursModel::dayRange() const
{
    auto dateTime = d->date.startOfDay(d->timeZone);
    // The next day may start not at the same time as this one because of DST.
    auto nextDayDateTime = d->date.addDays(1).startOfDay(d->timeZone);
    return QnTimePeriod::fromInterval(
        dateTime.toMSecsSinceEpoch(), nextDayDateTime.toMSecsSinceEpoch());
}

void DayHoursModel::registerQmlType()
{
    qmlRegisterType<DayHoursModel>("nx.vms.client.core", 1, 0, "DayHoursModel");
}

int DayHoursModel::rowCount(const QModelIndex& /*parent*/) const
{
    return kHoursPerDay;
}

QVariant DayHoursModel::data(const QModelIndex& index, int role) const
{
    const auto hour = index.row();

    if (!hasIndex(hour, index.column(), index.parent()))
        return QVariant();

    auto dateTime = d->date.startOfDay(d->timeZone);
    dateTime.setTime(QTime(hour, 0));

    // The hour skipped by a DST shift is moved forward by setTime(), it does not exist.
    const bool isHourValid = dateTime.isValid() && dateTime.time().hour() == hour;

    switch (role)
    {
        case Qt::DisplayRole:
            if (!d->amPmTime)
                return QString::number(hour).rightJustified(2, '0');
            return QString::number((hour == 0 || hour == 12) ? 12 : hour % 12);
        case HourRole:
            return hour;
        case HasArchiveRole:
            return d->hourHasArchive[(int) PeriodStorageType::currentCamera][hour];
        case AnyCameraHasArchiveRole:
            return d->hourHasArchive[(int) PeriodStorageType::allCameras][hour];
        case IsHourValidRole:
            return isHourValid;
        case TimeRangeRole:
        {
            if (!isHourValid)
                return QVariant();

            auto nextHourDateTime = d->date.startOfDay(d->timeZone);
            if (hour < 23)
            {
                static constexpr int kSecondsInHour = 3600;

                nextHourDateTime.setTime(QTime(hour + 1, 0));

                if (!nextHourDateTime.isValid())
                    nextHourDateTime = dateTime.addSecs(kSecondsInHour);
            }
            else
            {
                // The last hour ends at the start of the next day.
                nextHourDateTime = d->date.addDays(1).startOfDay(d->timeZone);
            }

            return QVariant::fromValue(QnTimePeriod::fromInterval(
                dateTime.toMSecsSinceEpoch(), nextHourDateTime.toMSecsSinceEpoch()));
        }
    }

    return QVariant();
}

QHash<int, QByteArray> DayHoursModel::roleNames() const
{
    static QHash<int, QByteArray> roleNames;
    if (roleNames.isEmpty())
    {
        roleNames = QAbstractListModel::roleNames();
        roleNames.insert({
            {HourRole, "hour"},
            {HasArchiveRole, "hasArchive"},
            {AnyCameraHasArchiveRole, "anyCameraHasArchive"},
            {IsHourValidRole, "isHourValid"},
            {TimeRangeRole, "timeRange"},
        });
    }
    return roleNames;
}

} // namespace nx::vms::client::core
