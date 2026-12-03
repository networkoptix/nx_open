// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "calendar_date.h"

#include <QtQml/QtQml>

namespace nx::vms::client::core {

CalendarDate::CalendarDate(const QDate& date):
    year(date.year()),
    month(date.month()),
    day(date.day())
{
}

QDate CalendarDate::toDate() const
{
    return QDate(year, month, day);
}

void CalendarDate::registerQmlType()
{
    qmlRegisterUncreatableType<CalendarDate>(
        "nx.vms.client.core", 1, 0, "CalendarDate", "CalendarDate is returned by CalendarUtils.");
}

} // namespace nx::vms::client::core
