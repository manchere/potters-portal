#include "NotificationsPanel.h"

#include <QDate>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
    QString text(const Notification &notification, const char *key)
    {
        return notification.data.value(QLatin1String(key)).toString();
    }

    QString sunday(const Notification &notification, const char *key = "service_date")
    {
        return QLocale().toString(QDate::fromString(text(notification, key), Qt::ISODate), QStringLiteral("ddd d MMMM"));
    }
}

NotificationsPanel::NotificationsPanel(QWidget *parent)
    : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
{
    // The rounded card is an inner widget, as in FramelessDialog.
    setAttribute(Qt::WA_TranslucentBackground);
    auto *card = new QWidget(this);
    card->setObjectName(QStringLiteral("notificationsCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(card);

    auto *title = new QLabel(tr("Notifications"), card);
    title->setObjectName(QStringLiteral("pageTitle"));
    m_markAllButton = new QPushButton(tr("Mark all read"), card);
    m_markAllButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_markAllButton, &QPushButton::clicked, this, &NotificationsPanel::markAllReadClicked);

    m_list = new QListWidget(card);
    m_list->setWordWrap(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setCursor(Qt::PointingHandCursor);
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        // A copy: whoever handles it may refresh the list.
        const Notification notification = m_notifications.value(m_list->row(item));
        close();
        emit activated(notification);
    });
    m_emptyLabel = new QLabel(tr("Nothing yet. News about duties and requests will show here."), card);
    m_emptyLabel->setObjectName(QStringLiteral("mutedLabel"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);

    auto *header = new QHBoxLayout;
    header->addWidget(title);
    header->addStretch();
    header->addWidget(m_markAllButton);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 12, 14, 14);
    layout->setSpacing(10);
    layout->addLayout(header);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_emptyLabel, 1);
    setFixedSize(400, 460);
    setNotifications({});
}

void NotificationsPanel::setNotifications(const QVector<Notification> &notifications)
{
    m_notifications = notifications;
    m_list->clear();
    bool anyUnread = false;
    for (const Notification &notification : notifications) {
        QStringList lines{titleFor(notification)};
        if (const QString detail = detailFor(notification); !detail.isEmpty()) {
            lines.append(detail);
        }
        lines.append(QLocale().toString(notification.createdAt.toLocalTime(), QStringLiteral("d MMM, HH:mm")));
        auto *item = new QListWidgetItem(lines.join(QLatin1Char('\n')), m_list);
        if (notification.read) {
            item->setForeground(m_list->palette().color(QPalette::Disabled, QPalette::Text));
        } else {
            anyUnread = true;
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
        }
    }
    m_list->setVisible(!notifications.isEmpty());
    m_emptyLabel->setVisible(notifications.isEmpty());
    m_markAllButton->setVisible(anyUnread);
}

void NotificationsPanel::openAt(const QPoint &topRight)
{
    move(topRight - QPoint(width(), 0));
    show();
}

QString NotificationsPanel::titleFor(const Notification &notification)
{
    const QString &kind = notification.kind;
    const QString duty = text(notification, "duty_type_name");
    const QString icon = text(notification, "duty_type_icon") + QStringLiteral("  ");
    const QString member = text(notification, "member_name");
    if (kind == QLatin1String("duty_assigned")) {
        return icon + tr("You're on %1").arg(duty);
    }
    if (kind == QLatin1String("duty_removed")) {
        return icon + tr("You're no longer on %1").arg(duty);
    }
    if (kind == QLatin1String("duty_moved")) {
        return icon + tr("%1 moved to another Sunday").arg(duty);
    }
    if (kind == QLatin1String("duty_reminder")) {
        return QStringLiteral("⏰  ") + tr("You're serving on %1").arg(sunday(notification));
    }
    if (kind == QLatin1String("request_new")) {
        return QStringLiteral("🙋  ") + tr("%1 asks for time off").arg(member);
    }
    if (kind == QLatin1String("request_approved")) {
        return QStringLiteral("✅  ") + tr("Time off approved");
    }
    if (kind == QLatin1String("request_denied")) {
        return QStringLiteral("❌  ") + tr("Time off denied");
    }
    if (kind == QLatin1String("feedback_new")) {
        return QStringLiteral("💬  ") + (member.isEmpty() ? tr("New feedback") : tr("New feedback from %1").arg(member));
    }
    if (kind == QLatin1String("item_status")) {
        const QString status = text(notification, "status");
        const QString item = text(notification, "item_name");
        return QStringLiteral("📦  ") + (status == QLatin1String("missing") ? tr("%1 is missing").arg(item)
            : status == QLatin1String("broken") ? tr("%1 is broken").arg(item)
                                                : tr("%1 is lost").arg(item));
    }
    return tr("Notification");
}

QString NotificationsPanel::detailFor(const Notification &notification)
{
    const QString &kind = notification.kind;
    if (kind == QLatin1String("duty_moved")) {
        return tr("From %1 to %2").arg(sunday(notification, "from_date"), sunday(notification));
    }
    if (kind == QLatin1String("duty_reminder")) {
        QStringList duties;
        for (const QJsonValue &duty : notification.data.value(QStringLiteral("duties")).toArray()) {
            duties.append(duty[QStringLiteral("icon")].toString() + QLatin1Char(' ') + duty[QStringLiteral("name")].toString());
        }
        return duties.join(QStringLiteral(", "));
    }
    if (kind == QLatin1String("feedback_new")) {
        return text(notification, "subject");
    }
    if (kind == QLatin1String("item_status")) {
        return QString();
    }
    if (kind.startsWith(QLatin1String("request_"))) {
        const QString about = QStringLiteral("%1, %2").arg(text(notification, "duty_type_name"), sunday(notification));
        const QString message = text(notification, "message");
        return message.isEmpty() ? about : about + QStringLiteral("\n“%1”").arg(message);
    }
    return sunday(notification);
}
