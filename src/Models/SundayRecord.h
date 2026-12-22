#pragma once

#include <QDate>
#include <QDateTime>
#include <QString>

// One Sunday's attendance (one headcount) and offering, as entered by an
// usher or an Admin (sunday_records table).
struct SundayRecord
{
    QDate serviceDate;
    int attendance = 0;
    // In euro cents; -1 while it isn't known yet.
    qint64 offeringCents = -1;
    QString notes;
    // Who saved it last (-1 if unknown or since deleted), and their name.
    int recordedBy = -1;
    QString recordedByName;
    QDateTime updatedAt;

    // False for a Sunday nobody has recorded yet.
    bool exists() const { return serviceDate.isValid(); }
    bool hasOffering() const { return offeringCents >= 0; }
};
