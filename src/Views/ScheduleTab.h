#pragma once

#include <QDate>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QVector>
#include <QWidget>

#include "MemberSundayDialog.h"
#include "Models/Duty.h"
#include "Models/DutyType.h"
#include "Models/NonAvailabilityRequest.h"
#include "Models/User.h"

class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;
class DutyController;
class NonAvailabilityRequestController;
class UserController;
class DutyTypeController;
class TeamController;
class QCheckBox;
class ScheduleBoard;
class MemberPalette;

// Leftmost tab (SCHEDULING_FUNCTIONAL_REQUIREMENTS.md FR-6/FR-7/FR-8): pick
// a Sunday from a scrollable list (e.g. "Sun 6 Sep 2026"), see every
// Member's duty (with color badge + duty icon) for it, and
// create/edit/delete duties right here via the "Assign Duty" button
// -- there is no separate Duties tab. New Member profiles are made on
// Taxonomy.
//
// The Sunday list shows past Sundays that had a schedule (orange), then
// every Sunday from the upcoming one on: the upcoming one green once it has
// duties, later ones gold once they do.
//
// A Sunday that has passed is read-only: nothing on it can be assigned,
// edited, deleted, or pasted over (DutyController enforces the same), though
// it can still be copied onto an upcoming Sunday.
//
// A List / Month toggle switches the Duties panel between the rows below
// and a month grid like a rota sheet: a row per Sunday, a column per duty
// type (see Views/ScheduleBoard), with a members list beside it that an
// Admin drags from to fill several Sundays at once. Members can be dragged
// between cells and slots, across Sundays too (swapping with whoever is
// there), and back to the list to take them off. "Delete Schedule"
// clears the selected Sunday. The choice of view is remembered.
//
// "Copy Schedule" / "Paste Schedule" (or Ctrl+C / Ctrl+V) copy one
// Sunday's whole schedule onto another -- e.g. reuse last month's
// Communion Sunday line-up -- via DutyController::copySchedule.
//
// For an Admin only: an "Absence Requests" panel lists the pending
// requests members sent from the mobile app (FR-5.1), with Approve / Deny
// (FR-5.2). Approving takes the member off that duty, leaving it for the
// Admin to fill; either way the member sees the outcome in the
// app. Duty rows note who asked to be absent from them. The mobile app
// writes to the database through the API server, not through this
// process, so the panel re-checks on a timer.
//
// Edits to the schedule (board drags, Assign / Edit / Delete, Paste,
// Delete Schedule, Fill with AI) are made on a copy kept in memory and
// shown at once; nothing reaches the database until "Save Changes" -- or
// until the Admin leaves the tab, signs out, or closes the app, which save
// them too. "Discard" drops them. The database is the remote Postgres, so
// a query per drag (and a full reload after each) made the tab crawl; the
// tab reads users, duty types and duties once per refresh instead.
class ScheduleTab : public QWidget
{
    Q_OBJECT

public:
    ScheduleTab(
        DutyController *dutyController,
        UserController *userController,
        DutyTypeController *dutyTypeController,
        TeamController *teamController,
        NonAvailabilityRequestController *requestController,
        QWidget *parent = nullptr);

public slots:
    void refresh();

    // Shows/hides the Assign Duty / Edit / Delete buttons --
    // scheduling and profile creation are Admin-only actions, and there's
    // no login gate blocking the rest of the app, so these simply don't
    // appear until an Admin unlocks via the title bar's lock icon. adminId
    // is the signed-in Admin, recorded on the absence requests they decide.
    void setAdminMode(bool isAdmin, int adminId);

    // Recolors the Sunday rows for the current theme (see
    // applySundayItemStyle); called after the theme is switched.
    void restyleSundayItems();

public:
    // Writes the unsaved schedule edits to the database in one go. True
    // when there were none or they were saved; otherwise says why and keeps
    // them.
    bool saveChanges();
    // Drops the unsaved edits, without asking.
    void discardChanges();
    bool hasUnsavedChanges() const;

private slots:
    void sundaySelectionChanged(QListWidgetItem *current, QListWidgetItem *previous);
    void sundaySearchChanged();
    void assignClicked();
    void editClicked();
    void deleteClicked();
    void memberDoubleClicked(QListWidgetItem *item);
    void copyScheduleClicked();
    void pasteScheduleClicked();
    void deleteScheduleClicked();
    // "Fill with AI": AI suggestions for the coming Sundays' empty
    // duties (AiFillDialog), saved once the Admin accepts them.
    void aiFillClicked();
    // Shows the board (true) or the list (false), and remembers it.
    void setBoardView(bool board);
    // What a drop on the board means (see ScheduleBoard's signals).
    void boardAddRequested(const QDate &date, int dutyTypeId, int memberId, int fromDutyId, int fromSlot);
    void boardSlotDropRequested(int dutyId, int slot, int memberId, int fromDutyId, int fromSlot);
    void boardRemoveRequested(int dutyId, int slot);
    // Re-reads the pending absence requests; rebuilds the panel only when
    // they changed, so a timer tick doesn't disturb the Admin.
    void reloadRequests();

private:
    void rebuildResults();
    // Fills the board (the month m_boardMonth) and the members list.
    void rebuildBoard();
    // Moves the board a number of months on (or back, when negative).
    void showBoardMonth(int monthsFromShown);
    // After a board change: reports an error, or reloads the Sunday.
    // Asks, then drops the unsaved edits.
    void discardClicked();
    // Reads members, duty types and duties from the database (the only
    // place the tab does), keeping the unsaved edits on top.
    void loadData();
    // m_duties = what's saved, with the unsaved edits applied.
    void rebuildWorkingCopy();
    // Lookups in what loadData read (with the unsaved edits).
    Duty dutyFor(int id) const;
    QVector<Duty> dutiesOn(const QDate &date) const;
    User userFor(int id) const;
    DutyType dutyTypeFor(int id) const;
    // Absence requests against date's duties, and who marked the Sundays
    // of month away -- read once each and kept until the next refresh.
    QVector<NonAvailabilityRequest> requestsOn(const QDate &date) const;
    QHash<QDate, QSet<int>> awayInMonth(const QDate &month) const;
    // Unsaved edits. A new duty gets a stand-in id (kFirstDraftId on) until
    // it's saved.
    void stageAdd(Duty duty);
    void stageUpdate(const Duty &duty);
    void stageRemove(int id);
    // After an edit: redraws the list and the selected Sunday.
    void scheduleEdited();
    // Save / Discard enabled, and "3 unsaved changes".
    void updateUnsavedState();
    void populateSundayList();
    // Hides Sunday rows that don't match the search box. Every word typed
    // must appear in the date or in one single duty on that Sunday
    // (its duty, member or support member), so "usher grace" finds the
    // Sundays Grace ushers, not ones where she merely serves.
    void applySundayFilter();
    void selectSunday(const QDate &date);
    // Applies the right look to a Sunday-list row: a distinct highlight
    // when it's the selected date; otherwise orange for a past Sunday,
    // green for the upcoming one once it has duties, gold for a later one
    // with duties, or the plain default.
    void applySundayItemStyle(QListWidgetItem *item, bool isSelected) const;
    QWidget *buildRow(const Duty &duty);
    // The member's name (and any notes) beside their badge. All rows' name
    // columns share one width (see fitMemberColumns), so duties line up.
    QWidget *buildMemberColumn(const QString &name, const QString &nameStyle, const QString &notes, QWidget *parent);
    // Fits the rows to the list's width: every name column gets the same
    // width (the longest name on this Sunday when there's room, less --
    // names end in "..." -- when not), and when even the shortest name
    // column leaves too little room, each duty's tag moves to its own
    // line. The duty tag always stays in view.
    void fitMemberColumns();
    // A duty's tag, inline or (stacked) on its own line; registered so fitMemberColumns can switch them.
    QWidget *buildDutyContent(const Duty &duty, QWidget *parent);
    void setRowsStacked(bool stacked);
    // Re-measures each list row's height after its layout changed.
    void updateRowHeights();
    // After the rows are built: measures them and sets the list's minimum
    // width, then fits the name columns.
    void finishRows();
    // "Combine each member's duties" view: one row for a member, with a
    // line per duty showing that duty and, for an Admin on
    // an upcoming Sunday, an Edit button for just that duty.
    QWidget *buildMemberRow(const User &member, const QVector<Duty> &duties);
    QWidget *buildDutyCell(const Duty &duty, QWidget *parent);
    QToolButton *buildEditButton(int dutyId, QWidget *parent);
    // Opens Edit Duty for one duty and saves it.
    void editDuty(int dutyId);
    // Absence requests panel: one card per pending request.
    void rebuildRequestsPanel();
    QWidget *buildRequestCard(const NonAvailabilityRequest &request);
    // "Grace asked to be absent" under a duty, for its pending and
    // approved requests (denied ones change nothing).
    QWidget *buildAbsenceNotes(const Duty &duty, QWidget *parent);
    void approveRequest(int requestId);
    void denyRequest(int requestId);
    // Duties only ever happen on Sundays -- rounds forward to the
    // Sunday of date's week (or date itself, if it's already Sunday).
    static QDate nearestSunday(const QDate &date);
    // Enables Copy/Paste for the selected Sunday and updates the
    // "Copied: ..." label.
    void updateCopyPasteState();
    // Enables/disables every action for the current login, selected
    // Sunday (past ones are read-only), and selected duty.
    void updateActionState();
    bool selectedSundayEditable() const;
    // Every Sunday userId is on duty (serving or backing up), has a
    // time-off request pending, or is away (marked away, or time off
    // approved) -- for the strip in the member's Sunday dialog.
    QHash<QDate, MemberSundayDialog::DayState> memberSundayStates(int userId) const;
    // Opens "Edit Member on Schedule" for memberId's duties on the selected
    // Sunday and applies the changes.
    void editMemberOnSchedule(int memberId);
    // Refits the name columns when the list is resized.
    bool eventFilter(QObject *watched, QEvent *event) override;
    // Picks up requests sent while another page was open.
    void showEvent(QShowEvent *event) override;
    // Leaving for another page saves the unsaved edits.
    void hideEvent(QHideEvent *event) override;

    DutyController *m_dutyController = nullptr;
    UserController *m_userController = nullptr;
    DutyTypeController *m_dutyTypeController = nullptr;
    TeamController *m_teamController = nullptr;
    NonAvailabilityRequestController *m_requestController = nullptr;

    QLineEdit *m_sundaySearch = nullptr;
    QLabel *m_noSundayMatchLabel = nullptr;
    QListWidget *m_sundayList = nullptr;
    QListWidget *m_resultsList = nullptr;
    QCheckBox *m_combineCheck = nullptr;
    QPushButton *m_assignButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_deleteScheduleButton = nullptr;
    QToolButton *m_listViewButton = nullptr;
    QToolButton *m_boardViewButton = nullptr;
    QStackedWidget *m_viewStack = nullptr;
    ScheduleBoard *m_board = nullptr;
    QScrollArea *m_boardScroll = nullptr;
    MemberPalette *m_palette = nullptr;
    QLabel *m_monthLabel = nullptr;
    // First day of the month the board shows (follows the selected Sunday,
    // or the month arrows), and of the one it last showed -- the same one
    // keeps its scroll position when rebuilt after a drop.
    QDate m_boardMonth;
    QDate m_boardShownMonth;
    QPushButton *m_saveButton = nullptr;
    QPushButton *m_discardButton = nullptr;
    QLabel *m_unsavedLabel = nullptr;
    QPushButton *m_copyButton = nullptr;
    QPushButton *m_pasteButton = nullptr;
    QPushButton *m_aiFillButton = nullptr;
    QLabel *m_copiedLabel = nullptr;
    QLabel *m_pastNotice = nullptr;
    QGroupBox *m_requestsBox = nullptr;
    QVBoxLayout *m_requestsLayout = nullptr;

    bool m_isAdmin = false;
    int m_adminId = -1;
    // Pending requests now shown in the panel.
    QVector<NonAvailabilityRequest> m_pendingRequests;
    // Requests against the selected Sunday's duties, by duty id (Admin
    // only; filled in rebuildResults).
    QHash<int, QVector<NonAvailabilityRequest>> m_requestsByDuty;
    QDate m_selectedDate;
    QSet<QDate> m_datesWithDuties;
    // Lower-cased text the search box matches against, one entry per
    // duty on that Sunday (each includes the date's own spellings),
    // or just the date text when it has none. Built in populateSundayList
    // so typing doesn't hit the database.
    QHash<QDate, QStringList> m_sundaySearchText;
    // -1 when no row is selected. On a combined member row it's that
    // member's first duty, and m_selectedMemberId is the member (-1 on
    // a single-duty row), so Edit/Delete act on all their duties.
    int m_selectedDutyId = -1;
    int m_selectedMemberId = -1;
    // Width of the widest duty pill on the open Sunday (rebuildResults).
    int m_dutyColumnWidth = 0;
    // Name columns of the rows now shown, the width they'd like (longest
    // name/notes, capped), and how wide a row is apart from its name column.
    QVector<QPointer<QWidget>> m_memberColumns;
    int m_nameColumnWidth = 0;
    int m_rowFixedWidth = 0;
    // The same, with every duty tag on its own line.
    int m_rowFixedWidthStacked = 0;
    QVector<QPointer<QWidget>> m_dutyContents;
    bool m_rowsStacked = false;
    bool m_fitting = false;
    // The Sunday whose schedule was last copied; invalid until Copy is
    // used. Only the date is kept -- the paste reads whatever is on that
    // Sunday at paste time.
    QDate m_copiedDate;

    // What loadData read: members and duty types (in name order, and by
    // id), and the duties as saved.
    QVector<User> m_userList;
    QHash<int, User> m_users;
    QVector<DutyType> m_dutyTypeList;
    QHash<int, DutyType> m_dutyTypes;
    QHash<int, Duty> m_savedDuties;
    // The duties as shown: the saved ones with the unsaved edits applied.
    QHash<int, Duty> m_duties;
    // The unsaved edits, by duty id.
    QHash<int, Duty> m_pendingAdds;
    QHash<int, Duty> m_pendingUpdates;
    QSet<int> m_pendingRemovals;
    // Far above any real duty id, so a stand-in id never clashes with one
    // (and, being positive, the board treats it like any duty).
    static constexpr int kFirstDraftId = 2000000000;
    int m_nextDraftId = kFirstDraftId;
    // Read on first use, cleared by loadData.
    mutable QHash<QDate, QVector<NonAvailabilityRequest>> m_requestsByDate;
    mutable QHash<QDate, QHash<QDate, QSet<int>>> m_awayByMonth;
};
