#pragma once

#include <QObject>
#include <QVector>

#include "Models/SundayRecord.h"
#include "Models/User.h"

// Sunday attendance and offering (sunday_records table), shared by the
// desktop Attendance page and the API server.
//
// Who may record: Admins, and members of the Ushering team -- any team
// whose name mentions "usher" (or the French "huissier"), so renaming it
// "Ushers" keeps working. Only Sundays that have come (today or earlier)
// can be recorded.
class SundayRecordController : public QObject
{
    Q_OBJECT

public:
    explicit SundayRecordController(QObject *parent = nullptr);

    // The record for date; !exists() when there's none.
    SundayRecord recordFor(const QDate &date) const;
    // Records from fromDate to toDate (inclusive), latest first.
    QVector<SundayRecord> recordsBetween(const QDate &fromDate, const QDate &toDate) const;

    bool canRecord(const User &user) const;
    // A Sunday, today or earlier.
    static bool isRecordableDate(const QDate &date);

    QString lastError() const { return m_lastError; }

public slots:
    // Creates or replaces the record for record.serviceDate, saved as
    // recordedBy.
    bool save(const SundayRecord &record, int recordedBy);
    bool remove(const QDate &date);

signals:
    void recordsChanged();

private:
    mutable QString m_lastError;
};
