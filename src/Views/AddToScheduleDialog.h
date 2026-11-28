#pragma once

#include "FramelessDialog.h"

#include <QDate>
#include <QVector>

#include "Models/Duty.h"
#include "Models/User.h"

class QLabel;
class QPlainTextEdit;
class DutyTypeController;
class MemberPickerField;
class SuggestLineEdit;

// Puts a Member on a Sunday's schedule in one go -- their name, one or
// more duties, and notes. Each duty becomes its own Duty row with the
// same Member and notes, and no backup (backups are set on the month
// board). (Creating a new Member profile is done from the Taxonomy tab.)
//
// The Schedule tab uses it with the Member's existing duties on that
// Sunday ("Edit Member on Schedule", from Edit Member or the member's
// Sunday summary): the Member is fixed, and the duties and notes start
// from what's there; each kept duty keeps its own backup.
// duties() is then the wanted set; ScheduleTab works out what to add,
// change and remove. When those duties have different notes the field
// starts empty, and leaving it empty keeps each duty's own -- see
// keepsEachNotes() -- so they can still differ per duty.
class AddToScheduleDialog : public FramelessDialog
{
    Q_OBJECT

public:
    AddToScheduleDialog(
        const QDate &serviceDate,
        const QVector<User> &members,
        DutyTypeController *dutyTypeController,
        QWidget *parent = nullptr,
        const QVector<Duty> &existingDuties = {});

    // One Duty per chosen duty type (id() < 0), all with the chosen
    // Member and notes, and no backup.
    QVector<Duty> duties() const;

    // True when the existing duties had different notes and the Notes
    // field was left empty: each kept duty keeps its own notes, and new
    // duties get none.
    bool keepsEachNotes() const;

private slots:
    void saveClicked();

private:
    QDate m_serviceDate;
    SuggestLineEdit *m_memberEdit = nullptr;
    MemberPickerField *m_dutyPicker = nullptr;
    QPlainTextEdit *m_notesEdit = nullptr;
    QLabel *m_errorLabel = nullptr;
    bool m_mixedNotes = false;
};
