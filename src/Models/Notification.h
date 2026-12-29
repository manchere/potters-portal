#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>

// One entry in a member's inbox (notifications table). Made by database
// triggers -- see migration 0031 for every kind and what its data holds.
// The apps write the text from kind + data, in their own language.
struct Notification
{
    int id = -1;
    QString kind; // e.g. "duty_assigned"
    QJsonObject data;
    bool read = false;
    QDateTime createdAt;
};
