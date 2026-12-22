#include "SundayRecordController.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include "Database/Database.h"

namespace
{
    const QString kSelect = QStringLiteral(
        "SELECT r.service_date, r.attendance, r.offering_cents, r.notes, "
        "r.recorded_by, u.name AS recorded_by_name, r.updated_at "
        "FROM sunday_records r LEFT JOIN users u ON u.id = r.recorded_by ");

    SundayRecord recordFromQuery(const QSqlQuery &query)
    {
        SundayRecord record;
        record.serviceDate = query.value(QStringLiteral("service_date")).toDate();
        record.attendance = query.value(QStringLiteral("attendance")).toInt();
        const QVariant offering = query.value(QStringLiteral("offering_cents"));
        record.offeringCents = offering.isNull() ? -1 : offering.toLongLong();
        record.notes = query.value(QStringLiteral("notes")).toString();
        const QVariant by = query.value(QStringLiteral("recorded_by"));
        record.recordedBy = by.isNull() ? -1 : by.toInt();
        record.recordedByName = query.value(QStringLiteral("recorded_by_name")).toString();
        record.updatedAt = query.value(QStringLiteral("updated_at")).toDateTime();
        return record;
    }
}

SundayRecordController::SundayRecordController(QObject *parent)
    : QObject(parent)
{
}

SundayRecord SundayRecordController::recordFor(const QDate &date) const
{
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(kSelect + QStringLiteral("WHERE r.service_date = :date"));
    query.bindValue(QStringLiteral(":date"), date);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return SundayRecord();
    }
    return query.next() ? recordFromQuery(query) : SundayRecord();
}

QVector<SundayRecord> SundayRecordController::recordsBetween(const QDate &fromDate, const QDate &toDate) const
{
    QVector<SundayRecord> records;
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(kSelect + QStringLiteral("WHERE r.service_date BETWEEN :from AND :to ORDER BY r.service_date DESC"));
    query.bindValue(QStringLiteral(":from"), fromDate);
    query.bindValue(QStringLiteral(":to"), toDate);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return records;
    }
    while (query.next()) {
        records.append(recordFromQuery(query));
    }
    return records;
}

bool SundayRecordController::canRecord(const User &user) const
{
    if (user.id() < 0) {
        return false;
    }
    if (user.isAdmin()) {
        return true;
    }
    if (user.teamId() <= 0) {
        return false;
    }
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(QStringLiteral(
        "SELECT 1 FROM teams WHERE id = :id AND (name ILIKE '%usher%' OR name ILIKE '%huissier%')"));
    query.bindValue(QStringLiteral(":id"), user.teamId());
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return query.next();
}

bool SundayRecordController::isRecordableDate(const QDate &date)
{
    return date.isValid() && date.dayOfWeek() == Qt::Sunday && date <= QDate::currentDate();
}

bool SundayRecordController::save(const SundayRecord &record, int recordedBy)
{
    if (!isRecordableDate(record.serviceDate)) {
        m_lastError = tr("Only a Sunday that has come can be recorded.");
        return false;
    }
    if (record.attendance < 0) {
        m_lastError = tr("Attendance can't be negative.");
        return false;
    }
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(QStringLiteral(
        "INSERT INTO sunday_records (service_date, attendance, offering_cents, notes, recorded_by) "
        "VALUES (:date, :attendance, :offering, :notes, :by) "
        "ON CONFLICT (service_date) DO UPDATE SET attendance = EXCLUDED.attendance, "
        "offering_cents = EXCLUDED.offering_cents, notes = EXCLUDED.notes, "
        "recorded_by = EXCLUDED.recorded_by, updated_at = now()"));
    query.bindValue(QStringLiteral(":date"), record.serviceDate);
    query.bindValue(QStringLiteral(":attendance"), record.attendance);
    query.bindValue(QStringLiteral(":offering"),
                    record.hasOffering() ? QVariant(record.offeringCents) : QVariant(QMetaType(QMetaType::LongLong)));
    query.bindValue(QStringLiteral(":notes"), record.notes.isNull() ? QStringLiteral("") : record.notes);
    query.bindValue(QStringLiteral(":by"), recordedBy > 0 ? QVariant(recordedBy) : QVariant(QMetaType(QMetaType::Int)));
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    emit recordsChanged();
    return true;
}

bool SundayRecordController::remove(const QDate &date)
{
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(QStringLiteral("DELETE FROM sunday_records WHERE service_date = :date"));
    query.bindValue(QStringLiteral(":date"), date);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    emit recordsChanged();
    return true;
}
