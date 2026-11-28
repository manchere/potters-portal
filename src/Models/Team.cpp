#include "Team.h"

Team::Team(int id, QString name, QString description, QString icon)
    : m_id(id)
    , m_name(std::move(name))
    , m_description(std::move(description))
{
    if (!icon.isEmpty()) {
        m_icon = std::move(icon);
    }
}

QString Team::iconAndName() const
{
    return m_icon + QStringLiteral(" ") + m_name;
}
