#pragma once

#include <QComboBox>
#include <QStringList>
#include <QVector>

// Drop-down of suggested emoji icons for a team (Ushers, Sound desk, ...)
// or a duty type (Singing, Preaching, ...), each shown with a short label
// so an Admin picks from a list instead of typing an emoji. Used by
// TeamEditDialog and DutyTypeEditDialog.
//
// While the icon is still the generic default (or one the picker chose
// itself), suggestFor() picks the entry whose keywords match the name
// being typed -- e.g. "Sound desk" proposes 🎚️. Once the Admin chooses
// an icon themselves, typing no longer changes it.
class EmojiPicker : public QComboBox
{
    Q_OBJECT

public:
    enum class Kind { Team, DutyType };

    EmojiPicker(Kind kind, const QString &icon, QWidget *parent = nullptr);

    QString icon() const;

    // The generic icon used when nothing more specific fits.
    static QString defaultIcon(Kind kind);

public slots:
    void suggestFor(const QString &name);

private:
    struct Choice
    {
        QString emoji;
        QString label;
        QStringList keywords; // lowercase, English and French
    };

    static QVector<Choice> choicesFor(Kind kind);
    void selectIcon(const QString &icon);

    Kind m_kind;
    QVector<Choice> m_choices;
    bool m_autoSuggest = false;
};
