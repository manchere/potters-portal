#pragma once

class NotificationController;
class QHttpServer;
class SessionController;
class UserController;

// The signed-in member's inbox:
//   GET  /api/notifications       {"unread": 2, "notifications": [...]}, newest first
//   POST /api/notifications/read  {"ids": [1, 2]}, or {"all": true}
void addNotificationRoutes(QHttpServer &server, SessionController &sessions, UserController &users,
                           NotificationController &notifications);
