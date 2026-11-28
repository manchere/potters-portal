#pragma once

#include <QColor>
#include <QString>

#include "Models/Item.h"

class QWidget;
class QLabel;

// Small colored "pill" label shared by the Items table (status column) and
// the card grid (status pill) so both views render statuses identically.
namespace Badge
{
    QColor statusColor(ItemStatus status);

    // The status as shown to people, in the app's language (e.g.
    // "Available" / "Disponible"). Filtering and the database keep using
    // itemStatusToString().
    QString statusName(ItemStatus status);

    // Light tint of `color` as background, full `color` as text.
    QLabel *make(const QString &text, const QColor &color, QWidget *parent);

    // A team (Ushers, Sound desk, ...) as a bordered, square-cornered
    // badge with its emoji icon -- deliberately unlike the rounded duty
    // pills so a Member's team never reads as one of their duties.
    // Styled by QLabel#teamBadge in Style.cpp.
    QLabel *team(const QString &icon, const QString &name, QWidget *parent);
}
