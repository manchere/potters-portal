#include "NotificationController.h"

#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

#include "Database/Database.h"

NotificationController::NotificationController(QObject *parent)
    : QObject(parent)
{
}

QVector<Notification> NotificationController::latestFor(int userId, int limit) const
{
    QVector<Notification> result;
    m_lastError.clear();
    Database::ensureConnected();

    QSqlQuery reminders;
    reminders.prepare(QStringLiteral("SELECT create_duty_reminders(:user_id)"));
    reminders.bindValue(QStringLiteral(":user_id"), userId);
    if (!reminders.exec()) {
        m_lastError = reminders.lastError().text();
        return result;
    }

    QSqlQuery query;
    query.prepare(QStringLiteral(
        "SELECT id, kind, data::text, read_at IS NOT NULL, created_at FROM notifications "
        "WHERE user_id = :user_id ORDER BY created_at DESC, id DESC LIMIT :limit"));
    query.bindValue(QStringLiteral(":user_id"), userId);
    query.bindValue(QStringLiteral(":limit"), limit);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return result;
    }
    while (query.next()) {
        Notification notification;
        notification.id = query.value(0).toInt();
        notification.kind = query.value(1).toString();
        notification.data = QJsonDocument::fromJson(query.value(2).toString().toUtf8()).object();
        notification.read = query.value(3).toBool();
        notification.createdAt = query.value(4).toDateTime();
        result.append(notification);
    }
    return result;
}

int NotificationController::unreadCount(int userId) const
{
    m_lastError.clear();
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(QStringLiteral("SELECT COUNT(*) FROM notifications WHERE user_id = :user_id AND read_at IS NULL"));
    query.bindValue(QStringLiteral(":user_id"), userId);
    if (!query.exec() || !query.next()) {
        m_lastError = query.lastError().text();
        return 0;
    }
    return query.value(0).toInt();
}

bool NotificationController::markRead(int userId, const QVector<int> &ids)
{
    if (ids.isEmpty()) {
        return true;
    }
    // The ids are ints, so they can go into the SQL directly.
    QStringList list;
    for (int id : ids) {
        list.append(QString::number(id));
    }
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(QStringLiteral(
        "UPDATE notifications SET read_at = now() WHERE user_id = :user_id AND read_at IS NULL AND id IN (%1)")
                      .arg(list.join(QLatin1Char(','))));
    query.bindValue(QStringLiteral(":user_id"), userId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

bool NotificationController::markAllRead(int userId)
{
    Database::ensureConnected();
    QSqlQuery query;
    query.prepare(QStringLiteral("UPDATE notifications SET read_at = now() WHERE user_id = :user_id AND read_at IS NULL"));
    query.bindValue(QStringLiteral(":user_id"), userId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}
