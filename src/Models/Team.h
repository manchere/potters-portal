#pragma once

#include <QString>

// A group of Members (e.g. Choir, Ushers, Media), managed from the desktop
// Taxonomy tab. Each Member belongs to at most one team (User::teamId).
class Team
{
public:
    Team() = default;
    Team(int id, QString name, QString description = QString(), QString icon = QString());

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; }

    QString description() const { return m_description; }
    void setDescription(const QString &description) { m_description = description; }

    // A single emoji shown inside the team's badge (TeamBadge).
    QString icon() const { return m_icon; }
    void setIcon(const QString &icon) { m_icon = icon; }

    // icon() + name(), e.g. "🎚️ Sound desk" -- for combo boxes and
    // suggestion lists where a badge widget doesn't fit.
    QString iconAndName() const;

private:
    int m_id = -1;
    QString m_name;
    QString m_description;
    QString m_icon = QStringLiteral("👥"); // busts in silhouette, generic default
};
