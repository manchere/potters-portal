#pragma once

#include <QObject>
#include <QVector>

#include "Models/Notification.h"

// Members' inboxes (notifications table), shared by the desktop app and the
// API server. Nothing here creates notifications for changes: database
// triggers do (migration 0031), whichever app made the change.
class NotificationController : public QObject
{
    Q_OBJECT

public:
    explicit NotificationController(QObject *parent = nullptr);

    // The member's latest notifications, newest first. Adds the reminder
    // for a duty in the next few days first, if it's due (that's why no
    // daily job is needed).
    QVector<Notification> latestFor(int userId, int limit = 50) const;
    int unreadCount(int userId) const;

    QString lastError() const { return m_lastError; }

public slots:
    // Only ever touches the member's own notifications.
    bool markRead(int userId, const QVector<int> &ids);
    bool markAllRead(int userId);

private:
    // Empty when the last read worked.
    mutable QString m_lastError;
};
