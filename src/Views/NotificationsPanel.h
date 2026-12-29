#pragma once

#include <QFrame>
#include <QVector>

#include "Models/Notification.h"

class QLabel;
class QListWidget;
class QPushButton;

// The signed-in member's inbox, dropped down from the title bar's bell.
// Closes on a click outside it. Unread entries are bold; picking one closes
// the panel and emits activated().
class NotificationsPanel : public QFrame
{
    Q_OBJECT

public:
    explicit NotificationsPanel(QWidget *parent = nullptr);

    void setNotifications(const QVector<Notification> &notifications);
    // Opens with its top right corner at a point on the screen.
    void openAt(const QPoint &topRight);

signals:
    void activated(const Notification &notification);
    void markAllReadClicked();

private:
    // "🎤 You're on Singing" and "Sunday 4 October", in the app's language.
    static QString titleFor(const Notification &notification);
    static QString detailFor(const Notification &notification);

    QVector<Notification> m_notifications;
    QListWidget *m_list = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QPushButton *m_markAllButton = nullptr;
};
