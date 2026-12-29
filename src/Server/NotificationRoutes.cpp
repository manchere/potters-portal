#include "NotificationRoutes.h"

#include <QHttpServer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "AuthMiddleware.h"
#include "Controllers/NotificationController.h"

using StatusCode = QHttpServerResponder::StatusCode;

static QHttpServerResponse errorResponse(const QString &message, StatusCode status)
{
    return QHttpServerResponse(QJsonObject{{QStringLiteral("error"), message}}, status);
}

void addNotificationRoutes(QHttpServer &server, SessionController &sessions, UserController &users,
                           NotificationController &notifications)
{
    server.route("/api/notifications", QHttpServerRequest::Method::Get,
                 [&sessions, &users, &notifications](const QHttpServerRequest &request) {
        User currentUser;
        if (!requireAuth(request, sessions, users, currentUser)) {
            return errorResponse(QStringLiteral("authentication required"), StatusCode::Unauthorized);
        }
        const QVector<Notification> latest = notifications.latestFor(currentUser.id());
        if (!notifications.lastError().isEmpty()) {
            return errorResponse(notifications.lastError(), StatusCode::InternalServerError);
        }
        QJsonArray list;
        for (const Notification &notification : latest) {
            list.append(QJsonObject{
                {QStringLiteral("id"), notification.id},
                {QStringLiteral("kind"), notification.kind},
                {QStringLiteral("data"), notification.data},
                {QStringLiteral("read"), notification.read},
                {QStringLiteral("created_at"), notification.createdAt.toUTC().toString(Qt::ISODate)},
            });
        }
        return QHttpServerResponse(QJsonObject{
            {QStringLiteral("unread"), notifications.unreadCount(currentUser.id())},
            {QStringLiteral("notifications"), list},
        });
    });

    server.route("/api/notifications/read", QHttpServerRequest::Method::Post,
                 [&sessions, &users, &notifications](const QHttpServerRequest &request) {
        User currentUser;
        if (!requireAuth(request, sessions, users, currentUser)) {
            return errorResponse(QStringLiteral("authentication required"), StatusCode::Unauthorized);
        }
        const QJsonObject body = QJsonDocument::fromJson(request.body()).object();
        const bool all = body.value(QStringLiteral("all")).toBool();
        QVector<int> ids;
        for (const QJsonValue &id : body.value(QStringLiteral("ids")).toArray()) {
            ids.append(id.toInt(-1));
        }
        if (!all && ids.isEmpty()) {
            return errorResponse(QStringLiteral("expected {\"ids\": [...]} or {\"all\": true}"), StatusCode::BadRequest);
        }
        if (!(all ? notifications.markAllRead(currentUser.id()) : notifications.markRead(currentUser.id(), ids))) {
            return errorResponse(notifications.lastError(), StatusCode::InternalServerError);
        }
        return QHttpServerResponse(QJsonObject{{QStringLiteral("ok"), true}});
    });
}
