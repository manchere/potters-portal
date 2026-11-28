#pragma once

#include "FramelessDialog.h"

#include <QDate>
#include <QHash>
#include <QVector>

#include "Models/Team.h"
#include "Models/Duty.h"
#include "Models/User.h"

class DutyTypeController;
class QScrollArea;
class UserController;

// Opened by double-clicking a member's row on the Schedule tab: who they
// are (badge, name, team, phone) and their part in the selected Sunday --
// the duties they serve (each with its backup and notes), the duties they
// back someone else up on, and a warning if they marked themselves away.
//
// "All Duties..." asks the caller to open their full history
// (allDutiesRequested); "Edit on Schedule" appears only when the caller
// allows editing (an Admin on an upcoming Sunday) and closes the dialog
// with editRequested() true.
//
// Across the top, a strip of the member's Sundays (a few weeks back to half
// a year ahead), every one the same square button, colored like the mobile
// app's Time off strip: red away (marked away, or time off approved),
// orange a time-off request pending, green on duty. The shown Sunday is
// outlined; clicking another closes the dialog with sundayRequested() set
// to it, so the caller can reopen it for that day.
class MemberSundayDialog : public FramelessDialog
{
    Q_OBJECT

public:
    enum class DayState { Free, OnDuty, Pending, Away };

    MemberSundayDialog(
        const User &member,
        const Team &team, // Team() (id < 0) when they aren't on one
        const QDate &sunday,
        const QVector<Duty> &sundayDuties,
        bool markedAway,
        // The member's state on each Sunday that isn't Free.
        const QHash<QDate, DayState> &memberSundays,
        bool canEdit,
        UserController *userController,
        DutyTypeController *dutyTypeController,
        QWidget *parent = nullptr);

    bool editRequested() const { return m_editRequested; }
    bool allDutiesRequested() const { return m_allDutiesRequested; }
    // The Sunday clicked on the strip; invalid when none was.
    QDate sundayRequested() const { return m_sundayRequested; }

protected:
    // Turns the mouse wheel into sideways scrolling on the strip.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *buildSundayStrip(const QDate &shown, const QHash<QDate, DayState> &memberSundays);

    bool m_editRequested = false;
    bool m_allDutiesRequested = false;
    QDate m_sundayRequested;
    QScrollArea *m_strip = nullptr;
};
