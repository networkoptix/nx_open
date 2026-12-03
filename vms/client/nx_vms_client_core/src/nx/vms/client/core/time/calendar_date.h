// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QDate>
#include <QtCore/QObject>

namespace nx::vms::client::core {

/**
 * Calendar date for QML. A QDate becomes a JS Date at the UTC start of the day there, so its parts
 * have to be read with the UTC getters, while the parts of this date are read directly.
 */
struct NX_VMS_CLIENT_CORE_API CalendarDate
{
    Q_GADGET

    Q_PROPERTY(int year MEMBER year CONSTANT)
    Q_PROPERTY(int month MEMBER month CONSTANT)
    Q_PROPERTY(int day MEMBER day CONSTANT)
    Q_PROPERTY(QDate date READ toDate CONSTANT)

public:
    int year = 0;
    int month = 0; //< From 1 to 12.
    int day = 0;

    CalendarDate() = default;
    explicit CalendarDate(const QDate& date);

    /** The same date, to assign it to a C++ property of the QDate type. */
    QDate toDate() const;

    bool operator==(const CalendarDate& other) const = default;

    static void registerQmlType();
};

} // namespace nx::vms::client::core
