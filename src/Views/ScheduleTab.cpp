#include "ScheduleTab.h"

#include "Style.h"

#include <algorithm>

#include <QLocale>
#include <QBrush>
#include <QCheckBox>
#include <QEvent>
#include <QFont>
#include <QGroupBox>
#include <QHideEvent>
#include <utility>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "AssignDutyDialog.h"
#include "ActionBar.h"
#include "AddToScheduleDialog.h"
#include "AiFillDialog.h"
#include "ElidedLabel.h"
#include "MemberSundayDialog.h"
#include "Controllers/TeamController.h"
#include "Controllers/AvailabilityController.h"
#include "MemberBadge.h"
#include "Controllers/DutyController.h"
#include "Controllers/DutyTypeController.h"
#include "Controllers/NonAvailabilityRequestController.h"
#include "Controllers/UserController.h"
#include "MemberStatsDialog.h"
#include "Models/Duty.h"
#include "Models/DutyType.h"
#include "Models/User.h"

#include "MessageDialog.h"
#include "ScheduleBoard.h"

namespace
{
    // Upcoming Sundays run through the end of October next year (past
    // ones are listed only when they had a schedule).
    // Where the List / Board choice is remembered (same QSettings location
    // as the theme, see Style.cpp).
    const char *kSettingsOrg = "PottersPortal";
    const char *kSettingsApp = "PottersPortal";
    const char *kBoardViewKey = "scheduleBoardView";

    QDate sundayListEnd(const QDate &today)
    {
        return QDate(today.year() + 1, 10, 31);
    }

    QString formatSunday(const QDate &date)
    {
        // e.g. "Sun 6 Sep 2026", per SCHEDULING_FUNCTIONAL_REQUIREMENTS.md.
        return QLocale().toString(date, QStringLiteral("ddd d MMM yyyy"));
    }

    // Every way someone might type a Sunday into the search box: the list's
    // own "Sun 6 Sep 2026", the spelled-out "Sunday 6 September 2026",
    // "06/09/2026" and ISO "2026-09-06".
    QString sundaySearchText(const QDate &date)
    {
        return QStringList{
            formatSunday(date),
            QLocale().toString(date, QStringLiteral("dddd d MMMM yyyy")),
            date.toString(QStringLiteral("dd/MM/yyyy")),
            date.toString(Qt::ISODate),
        }.join(QLatin1Char(' ')).toLower();
    }
}

ScheduleTab::ScheduleTab(
    DutyController *dutyController,
    UserController *userController,
    DutyTypeController *dutyTypeController,
    TeamController *teamController,
    NonAvailabilityRequestController *requestController,
    QWidget *parent)
    : QWidget(parent)
    , m_dutyController(dutyController)
    , m_userController(userController)
    , m_dutyTypeController(dutyTypeController)
    , m_teamController(teamController)
    , m_requestController(requestController)
{
    auto *title = new QLabel(tr("Schedule"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(
        tr("Pick a Sunday to see who's serving, and assign duties for it. "
           "Double-click a member to see their part in that Sunday."),
        this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);

    m_saveButton = new QPushButton(tr("Save Changes"), this);
    m_saveButton->setToolTip(tr("Save your schedule changes. They're also saved when you leave this page."));
    connect(m_saveButton, &QPushButton::clicked, this, [this] { saveChanges(); });
    m_discardButton = new QPushButton(tr("Discard"), this);
    m_discardButton->setObjectName(QStringLiteral("secondaryButton"));
    m_discardButton->setToolTip(tr("Undo the schedule changes made since the last save"));
    connect(m_discardButton, &QPushButton::clicked, this, &ScheduleTab::discardClicked);
    m_unsavedLabel = new QLabel(this);
    m_unsavedLabel->setObjectName(QStringLiteral("accentLabel"));
    m_unsavedLabel->setWordWrap(true);
    auto *saveShortcut = new QShortcut(QKeySequence::Save, this);
    saveShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(saveShortcut, &QShortcut::activated, this, [this] { saveChanges(); });

    m_assignButton = new QPushButton(tr("Assign Duty"), this);
    connect(m_assignButton, &QPushButton::clicked, this, &ScheduleTab::assignClicked);
    m_copyButton = new QPushButton(tr("Copy Schedule"), this);
    m_copyButton->setObjectName(QStringLiteral("secondaryButton"));
    m_copyButton->setToolTip(tr("Copy this Sunday's duties (Ctrl+C)"));
    connect(m_copyButton, &QPushButton::clicked, this, &ScheduleTab::copyScheduleClicked);
    m_pasteButton = new QPushButton(tr("Paste Schedule"), this);
    m_pasteButton->setObjectName(QStringLiteral("secondaryButton"));
    m_pasteButton->setToolTip(tr("Paste the copied duties onto this Sunday (Ctrl+V)"));
    connect(m_pasteButton, &QPushButton::clicked, this, &ScheduleTab::pasteScheduleClicked);
    m_aiFillButton = new QPushButton(tr("Fill with AI"), this);
    m_aiFillButton->setObjectName(QStringLiteral("secondaryButton"));
    m_aiFillButton->setToolTip(tr("Let AI suggest who serves on the empty duties of the coming Sundays"));
    connect(m_aiFillButton, &QPushButton::clicked, this, &ScheduleTab::aiFillClicked);
    m_copiedLabel = new QLabel(this);
    m_copiedLabel->setObjectName(QStringLiteral("accentLabel"));

    auto *copyShortcut = new QShortcut(QKeySequence::Copy, this);
    copyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyShortcut, &QShortcut::activated, this, &ScheduleTab::copyScheduleClicked);
    auto *pasteShortcut = new QShortcut(QKeySequence::Paste, this);
    pasteShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(pasteShortcut, &QShortcut::activated, this, &ScheduleTab::pasteScheduleClicked);

    m_sundayList = new QListWidget(this);
    m_sundayList->setFixedWidth(200);
    connect(m_sundayList, &QListWidget::currentItemChanged, this, &ScheduleTab::sundaySelectionChanged);

    m_resultsList = new QListWidget(this);
    m_resultsList->setAlternatingRowColors(true);
    // Rows always fit the list's width (names shorten instead), so there's
    // never anything to scroll sideways to.
    m_resultsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_resultsList->viewport()->installEventFilter(this);
    connect(m_resultsList, &QListWidget::currentRowChanged, this, [this](int row) {
        QListWidgetItem *item = row >= 0 ? m_resultsList->item(row) : nullptr;
        m_selectedDutyId = item ? item->data(Qt::UserRole).toInt() : -1;
        m_selectedMemberId = item && item->data(Qt::UserRole + 1).isValid()
            ? item->data(Qt::UserRole + 1).toInt() : -1;
        updateActionState();
    });
    connect(m_resultsList, &QListWidget::itemDoubleClicked, this, &ScheduleTab::memberDoubleClicked);

    m_combineCheck = new QCheckBox(tr("Combine each member's duties into one row"), this);
    m_combineCheck->setToolTip(tr("Show one row per member with all their duties. Each duty can still be edited "
        "on its own."));
    connect(m_combineCheck, &QCheckBox::toggled, this, &ScheduleTab::rebuildResults);

    m_editButton = new QPushButton(tr("Edit"), this);
    m_editButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_editButton, &QPushButton::clicked, this, &ScheduleTab::editClicked);
    m_deleteButton = new QPushButton(tr("Delete"), this);
    m_deleteButton->setObjectName(QStringLiteral("dangerButton"));
    connect(m_deleteButton, &QPushButton::clicked, this, &ScheduleTab::deleteClicked);
    m_deleteScheduleButton = new QPushButton(tr("Delete Schedule"), this);
    m_deleteScheduleButton->setObjectName(QStringLiteral("dangerButton"));
    m_deleteScheduleButton->setToolTip(tr("Delete every duty on this Sunday"));
    connect(m_deleteScheduleButton, &QPushButton::clicked, this, &ScheduleTab::deleteScheduleClicked);

    // List / Board toggle, like the Items page's List / Cards.
    m_listViewButton = new QToolButton(this);
    m_listViewButton->setObjectName(QStringLiteral("viewToggleButton"));
    m_listViewButton->setProperty("position", QStringLiteral("first"));
    m_listViewButton->setText(tr("List"));
    m_listViewButton->setCheckable(true);
    m_listViewButton->setToolTip(tr("One row per duty"));
    connect(m_listViewButton, &QToolButton::clicked, this, [this] { setBoardView(false); });
    m_boardViewButton = new QToolButton(this);
    m_boardViewButton->setObjectName(QStringLiteral("viewToggleButton"));
    m_boardViewButton->setProperty("position", QStringLiteral("last"));
    m_boardViewButton->setText(tr("Month"));
    m_boardViewButton->setCheckable(true);
    m_boardViewButton->setToolTip(tr("The whole month as a grid: a row per Sunday, a column per duty. "
                                      "Drag members in to fill several Sundays at once."));
    connect(m_boardViewButton, &QToolButton::clicked, this, [this] { setBoardView(true); });

    m_board = new ScheduleBoard(this);
    m_board->setObjectName(QStringLiteral("boardSurface"));
    connect(m_board, &ScheduleBoard::addRequested, this, &ScheduleTab::boardAddRequested);
    connect(m_board, &ScheduleBoard::slotDropRequested, this, &ScheduleTab::boardSlotDropRequested);
    connect(m_board, &ScheduleBoard::removeRequested, this, &ScheduleTab::boardRemoveRequested);
    m_boardScroll = new QScrollArea(this);
    m_boardScroll->setWidget(m_board);
    m_boardScroll->setWidgetResizable(true);
    m_boardScroll->setFrameShape(QFrame::NoFrame);
    m_boardScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_palette = new MemberPalette(this);
    connect(m_palette, &MemberPalette::removeRequested, this, &ScheduleTab::boardRemoveRequested);

    auto *listPage = new QWidget(this);
    auto *listPageLayout = new QVBoxLayout(listPage);
    listPageLayout->setContentsMargins(0, 0, 0, 0);
    listPageLayout->addWidget(m_resultsList);
    connect(m_board, &ScheduleBoard::dateActivated, this, [this](const QDate &date) { selectSunday(date); });

    // "‹ September 2026 ›" above the grid.
    auto *previousMonth = new QToolButton(this);
    previousMonth->setObjectName(QStringLiteral("dutyEditButton"));
    previousMonth->setText(QStringLiteral("‹"));
    previousMonth->setToolTip(tr("Previous month"));
    connect(previousMonth, &QToolButton::clicked, this, [this] { showBoardMonth(-1); });
    auto *nextMonth = new QToolButton(this);
    nextMonth->setObjectName(QStringLiteral("dutyEditButton"));
    nextMonth->setText(QStringLiteral("›"));
    nextMonth->setToolTip(tr("Next month"));
    connect(nextMonth, &QToolButton::clicked, this, [this] { showBoardMonth(1); });
    m_monthLabel = new QLabel(this);
    m_monthLabel->setObjectName(QStringLiteral("boardMonthTitle"));
    auto *monthHint = new QLabel(tr("Fill several Sundays at once: drag members into any upcoming Sunday's cells. "
                                    "Click a date to pick that Sunday."), this);
    monthHint->setObjectName(QStringLiteral("mutedLabel"));
    monthHint->setWordWrap(true);
    auto *monthRow = new QHBoxLayout;
    monthRow->setSpacing(8);
    monthRow->addWidget(previousMonth);
    monthRow->addWidget(m_monthLabel);
    monthRow->addWidget(nextMonth);
    monthRow->addSpacing(12);
    monthRow->addWidget(monthHint, 1);

    m_boardScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto *boardColumns = new QHBoxLayout;
    boardColumns->setSpacing(12);
    boardColumns->addWidget(m_palette);
    boardColumns->addWidget(m_boardScroll, 1);
    auto *boardPage = new QWidget(this);
    auto *boardPageLayout = new QVBoxLayout(boardPage);
    boardPageLayout->setContentsMargins(0, 0, 0, 0);
    boardPageLayout->setSpacing(8);
    boardPageLayout->addLayout(monthRow);
    boardPageLayout->addLayout(boardColumns, 1);
    m_viewStack = new QStackedWidget(this);
    m_viewStack->addWidget(listPage);
    m_viewStack->addWidget(boardPage);

    auto *actionBar = new ActionBar(this);
    actionBar->addWidget(m_saveButton);
    actionBar->addWidget(m_discardButton);
    actionBar->addWidget(m_unsavedLabel);
    actionBar->addSeparator();
    actionBar->addWidget(m_assignButton);
    actionBar->addWidget(m_editButton);
    actionBar->addSeparator();
    actionBar->addWidget(m_copyButton);
    actionBar->addWidget(m_pasteButton);
    actionBar->addWidget(m_copiedLabel);
    actionBar->addSeparator();
    actionBar->addWidget(m_aiFillButton);
    actionBar->addStretch();
    actionBar->addWidget(m_deleteButton);
    actionBar->addWidget(m_deleteScheduleButton);

    m_pastNotice = new QLabel(tr("This Sunday has passed, so its schedule is read-only."), this);
    m_pastNotice->setObjectName(QStringLiteral("accentLabel"));
    m_pastNotice->setWordWrap(true);
    m_pastNotice->hide();

    // Absence requests from the mobile app (Admin only; hidden while there
    // are none). The cards scroll once there are more than a few.
    auto *requestsContent = new QWidget(this);
    m_requestsLayout = new QVBoxLayout(requestsContent);
    m_requestsLayout->setContentsMargins(0, 0, 0, 0);
    m_requestsLayout->setSpacing(8);
    auto *requestsScroll = new QScrollArea(this);
    requestsScroll->setWidget(requestsContent);
    requestsScroll->setWidgetResizable(true);
    requestsScroll->setFrameShape(QFrame::NoFrame);
    requestsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    requestsScroll->setMaximumHeight(240);
    auto *requestsBoxLayout = new QVBoxLayout;
    requestsBoxLayout->addWidget(requestsScroll);
    m_requestsBox = new QGroupBox(tr("Absence Requests"), this);
    m_requestsBox->setLayout(requestsBoxLayout);
    m_requestsBox->hide();

    setAdminMode(false, -1);

    auto *resultsLayout = new QVBoxLayout;
    auto *viewRow = new QHBoxLayout;
    viewRow->setSpacing(0);
    viewRow->addWidget(m_listViewButton);
    viewRow->addWidget(m_boardViewButton);
    viewRow->addSpacing(16);
    viewRow->addWidget(m_combineCheck);
    viewRow->addStretch();
    resultsLayout->addWidget(m_pastNotice);
    resultsLayout->addLayout(viewRow);
    resultsLayout->addWidget(m_viewStack, 1);
    auto *resultsBox = new QGroupBox(tr("Duties"), this);
    resultsBox->setLayout(resultsLayout);

    m_sundaySearch = new QLineEdit(this);
    m_sundaySearch->setFixedWidth(200);
    m_sundaySearch->setPlaceholderText(tr("Search date, duty, name..."));
    m_sundaySearch->setToolTip(tr("Find Sundays by date (e.g. \"27 Sep\" or \"October\"), by duty, or by a member's first or last name"));
    m_sundaySearch->setClearButtonEnabled(true);
    connect(m_sundaySearch, &QLineEdit::textChanged, this, &ScheduleTab::sundaySearchChanged);

    m_noSundayMatchLabel = new QLabel(tr("No Sundays match."), this);
    m_noSundayMatchLabel->setObjectName(QStringLiteral("mutedLabel"));
    m_noSundayMatchLabel->hide();

    auto *sundayBox = new QGroupBox(tr("Sundays"), this);
    auto *sundayLayout = new QVBoxLayout;
    sundayLayout->addWidget(m_sundaySearch);
    sundayLayout->addWidget(m_noSundayMatchLabel);
    sundayLayout->addWidget(m_sundayList);
    sundayBox->setLayout(sundayLayout);

    auto *rightColumn = new QVBoxLayout;
    rightColumn->setSpacing(12);
    rightColumn->addWidget(m_requestsBox);
    rightColumn->addWidget(resultsBox, 1);

    auto *columns = new QHBoxLayout;
    columns->setSpacing(16);
    columns->addWidget(sundayBox);
    columns->addLayout(rightColumn, 1);

    auto *content = new QVBoxLayout;
    content->setSpacing(12);
    content->addWidget(title);
    content->addWidget(subtitle);
    content->addSpacing(6);
    content->addLayout(columns);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(16);
    layout->addLayout(content, 1);
    layout->addWidget(actionBar);

    const QSettings settings(QString::fromLatin1(kSettingsOrg), QString::fromLatin1(kSettingsApp));
    setBoardView(settings.value(QString::fromLatin1(kBoardViewKey), false).toBool());

    loadData();
    populateSundayList();
    selectSunday(nearestSunday(QDate::currentDate()));
}

namespace
{
    // Name columns never get narrower than this, nor wider than the max;
    // between the two they follow the longest name on the Sunday.
    constexpr int kMinNameWidth = 70;
    constexpr int kMaxNameWidth = 240;
    constexpr int kNameToDutyGap = 16;

    QLabel *makeDutyPill(const QString &text, QWidget *parent)
    {
        auto *pill = new QLabel(text, parent);
        pill->setObjectName(QStringLiteral("dutyPill"));
        pill->setToolTip(text);
        pill->ensurePolished();
        // Always its natural size: squeezed shorter (e.g. in a combined
        // member row) the rounded background would lose its corners.
        // A few spare pixels so emoji (drawn from a fallback font that can
        // run wider than measured) never eat into the padding.
        pill->setFixedSize(pill->sizeHint() + QSize(6, 2));
        return pill;
    }

    // Fits the list row to its widget, so nothing is cut off at the
    // bottom.
    void setRowWidget(QListWidget *list, QListWidgetItem *item, QWidget *row)
    {
        row->ensurePolished();
        if (row->layout()) {
            row->layout()->activate();
        }
        const int height = std::max(row->sizeHint().height(), row->minimumSizeHint().height());
        item->setSizeHint(QSize(0, std::max(52, height + 4)));
        list->setItemWidget(item, row);
    }
}

QWidget *ScheduleTab::buildMemberColumn(const QString &name, const QString &nameStyle, const QString &notes,
                                       QWidget *parent)
{
    auto *column = new QWidget(parent);
    column->setFixedWidth(kMinNameWidth); // widened by fitMemberColumns()
    auto *layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    layout->addStretch();
    auto *nameLabel = new ElidedLabel(name, column);
    nameLabel->setObjectName(nameStyle);
    nameLabel->ensurePolished();
    layout->addWidget(nameLabel);
    int wanted = nameLabel->sizeHint().width();
    if (!notes.isEmpty()) {
        auto *notesLabel = new ElidedLabel(notes, column);
        notesLabel->setObjectName(QStringLiteral("mutedLabel"));
        notesLabel->ensurePolished();
        layout->addWidget(notesLabel);
        wanted = std::max(wanted, notesLabel->sizeHint().width());
    }
    layout->addStretch();
    m_nameColumnWidth = std::clamp(std::max(m_nameColumnWidth, wanted), kMinNameWidth, kMaxNameWidth);
    m_memberColumns.append(column);
    return column;
}

void ScheduleTab::fitMemberColumns()
{
    if (m_fitting) {
        return;
    }
    m_fitting = true;
    const int available = m_resultsList->viewport()->width();
    // Side by side while the shortest name column still fits beside it.
    const bool stacked = available < m_rowFixedWidth + kMinNameWidth;
    if (stacked != m_rowsStacked) {
        setRowsStacked(stacked);
    }
    const int fixed = stacked ? m_rowFixedWidthStacked : m_rowFixedWidth;
    const int width = std::clamp(available - fixed, kMinNameWidth, std::max(kMinNameWidth, m_nameColumnWidth));
    for (const QPointer<QWidget> &column : std::as_const(m_memberColumns)) {
        if (column && column->width() != width) {
            column->setFixedWidth(width);
        }
    }
    m_fitting = false;
}

void ScheduleTab::setRowsStacked(bool stacked)
{
    m_rowsStacked = stacked;
    for (const QPointer<QWidget> &content : std::as_const(m_dutyContents)) {
        if (auto *layout = content ? qobject_cast<QBoxLayout *>(content->layout()) : nullptr) {
            layout->setDirection(stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
            layout->setSpacing(stacked ? 4 : 12);
        }
    }
    updateRowHeights();
}

void ScheduleTab::updateRowHeights()
{
    for (int i = 0; i < m_resultsList->count(); ++i) {
        QListWidgetItem *item = m_resultsList->item(i);
        QWidget *row = m_resultsList->itemWidget(item);
        if (row && row->layout()) {
            row->layout()->activate();
            const int height = std::max(row->sizeHint().height(), row->minimumSizeHint().height());
            item->setSizeHint(QSize(0, std::max(52, height + 4)));
        }
    }
}

bool ScheduleTab::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_resultsList->viewport() && event->type() == QEvent::Resize) {
        fitMemberColumns();
    }
    return QWidget::eventFilter(watched, event);
}

// The duty's pill in a column m_dutyColumnWidth wide, so the pills line
// up from row to row.
QWidget *ScheduleTab::buildDutyCell(const Duty &duty, QWidget *parent)
{
    auto *cell = new QWidget(parent);
    cell->setFixedWidth(m_dutyColumnWidth);
    auto *layout = new QHBoxLayout(cell);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(makeDutyPill(dutyTypeFor(duty.dutyTypeId()).iconAndName(), cell), 0, Qt::AlignVCenter);
    layout->addStretch();
    return cell;
}

// Opens Edit Duty for just this duty. Only added for an Admin on an
// upcoming Sunday.
QToolButton *ScheduleTab::buildEditButton(int dutyId, QWidget *parent)
{
    auto *editButton = new QToolButton(parent);
    editButton->setObjectName(QStringLiteral("dutyEditButton"));
    editButton->setText(tr("Edit"));
    editButton->setToolTip(tr("Edit just this duty"));
    editButton->setCursor(Qt::PointingHandCursor);
    connect(editButton, &QToolButton::clicked, this, [this, dutyId] { editDuty(dutyId); });
    return editButton;
}

// One duty, laid out across the full row: the member (badge, name in
// bold, any notes beneath), the duty as an icon pill, and
// (for an Admin on an upcoming Sunday) an Edit button.
QWidget *ScheduleTab::buildRow(const Duty &duty)
{
    auto *row = new QWidget(m_resultsList);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(10, 6, 12, 6);
    layout->setSpacing(12);

    const User member = userFor(duty.memberId());
    if (member.id() >= 0) {
        layout->addWidget(MemberBadge::make(member.name(), member.color(), 32, row));
    } else {
        // Unfilled duty (or a deleted Member): an empty grey circle.
        auto *placeholder = new QLabel(row);
        placeholder->setFixedSize(32, 32);
        placeholder->setObjectName(QStringLiteral("avatarPlaceholder"));
        layout->addWidget(placeholder);
    }
    layout->addWidget(member.id() >= 0
        ? buildMemberColumn(member.name(), QStringLiteral("dutyMemberName"), duty.notes(), row)
        : buildMemberColumn(QString(), QStringLiteral("dutyUnfilled"), duty.notes(), row));
    layout->addSpacing(kNameToDutyGap);
    layout->addWidget(buildDutyContent(duty, row), 1);
    if (m_isAdmin && selectedSundayEditable()) {
        layout->addWidget(buildEditButton(duty.id(), row));
    }
    return row;
}

QWidget *ScheduleTab::buildDutyContent(const Duty &duty, QWidget *parent)
{
    auto *content = new QWidget(parent);
    auto *layout = new QBoxLayout(m_rowsStacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(m_rowsStacked ? 4 : 12);
    layout->addWidget(buildDutyCell(duty, content));
    layout->addStretch(1);
    m_dutyContents.append(content);

    QWidget *notes = buildAbsenceNotes(duty, parent);
    if (!notes) {
        return content;
    }
    // The notes go under the duty, whichever way it's laid
    // out (setRowsStacked only flips content's own layout).
    auto *wrapper = new QWidget(parent);
    auto *wrapperLayout = new QVBoxLayout(wrapper);
    wrapperLayout->setContentsMargins(0, 0, 0, 0);
    wrapperLayout->setSpacing(3);
    content->setParent(wrapper);
    notes->setParent(wrapper);
    wrapperLayout->addWidget(content);
    wrapperLayout->addWidget(notes);
    return wrapper;
}

QWidget *ScheduleTab::buildAbsenceNotes(const Duty &duty, QWidget *parent)
{
    if (!m_isAdmin) {
        return nullptr;
    }
    QWidget *notes = nullptr;
    QVBoxLayout *layout = nullptr;
    for (const NonAvailabilityRequest &request : m_requestsByDuty.value(duty.id())) {
        if (request.status() == RequestStatus::Denied) {
            continue;
        }
        if (!notes) {
            notes = new QWidget(parent);
            layout = new QVBoxLayout(notes);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(1);
        }
        const QString name = userFor(request.userId()).name();
        const bool approved = request.status() == RequestStatus::Approved;
        auto *label = new ElidedLabel(approved
            ? tr("🙋 %1 asked to be absent · approved").arg(name)
            : tr("⏳ %1 asked to be absent · waiting for your answer").arg(name), notes);
        label->setObjectName(approved ? QStringLiteral("absenceApproved") : QStringLiteral("absencePending"));
        label->setToolTip(tr("Reason: %1").arg(request.message()));
        layout->addWidget(label);
    }
    return notes;
}

// One member with all their duties on this Sunday: badge and name (with
// any notes) on the left, then a line per duty -- its pill and an Edit
// button for just that duty.
QWidget *ScheduleTab::buildMemberRow(const User &member, const QVector<Duty> &duties)
{
    auto *row = new QWidget(m_resultsList);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(10, 6, 12, 6);
    layout->setSpacing(12);

    layout->addWidget(MemberBadge::make(member.name(), member.color(), 32, row), 0, Qt::AlignTop);
    QStringList notes;
    for (const Duty &duty : duties) {
        if (!duty.notes().isEmpty() && !notes.contains(duty.notes())) {
            notes.append(duty.notes());
        }
    }
    auto *memberColumn = buildMemberColumn(member.name(), QStringLiteral("dutyMemberName"),
                                           notes.join(QStringLiteral(" · ")), row);
    layout->addWidget(memberColumn, 0, Qt::AlignTop);
    layout->addSpacing(kNameToDutyGap);

    const bool canEdit = m_isAdmin && selectedSundayEditable();
    auto *dutiesColumn = new QWidget(row);
    auto *dutiesLayout = new QVBoxLayout(dutiesColumn);
    dutiesLayout->setContentsMargins(0, 0, 0, 0);
    dutiesLayout->setSpacing(6);
    for (const Duty &duty : duties) {
        auto *line = new QWidget(dutiesColumn);
        auto *lineLayout = new QHBoxLayout(line);
        lineLayout->setContentsMargins(0, 1, 0, 1);
        lineLayout->setSpacing(12);
        lineLayout->addWidget(buildDutyContent(duty, line), 1);
        if (canEdit) {
            lineLayout->addWidget(buildEditButton(duty.id(), line));
        }
        dutiesLayout->addWidget(line);
    }
    layout->addWidget(dutiesColumn, 1);

    return row;
}

void ScheduleTab::setAdminMode(bool isAdmin, int adminId)
{
    // Signing out saves the Admin's edits (or, if that fails, drops them:
    // nobody else may make them).
    if (m_isAdmin && !isAdmin && !saveChanges()) {
        discardChanges();
    }
    m_isAdmin = isAdmin;
    m_adminId = isAdmin ? adminId : -1;
    m_assignButton->setVisible(isAdmin);
    m_deleteScheduleButton->setVisible(isAdmin);
    m_copyButton->setVisible(isAdmin);
    m_pasteButton->setVisible(isAdmin);
    m_aiFillButton->setVisible(isAdmin);
    m_copiedLabel->setVisible(isAdmin);
    updateUnsavedState();
    reloadRequests();
    updateActionState();
    // Rows carry per-duty Edit buttons only an Admin sees.
    if (m_selectedDate.isValid()) {
        rebuildResults();
    }
}

bool ScheduleTab::selectedSundayEditable() const
{
    return DutyController::isEditableDate(m_selectedDate);
}

void ScheduleTab::updateActionState()
{
    const bool editable = m_isAdmin && selectedSundayEditable();
    const bool hasDuty = m_selectedDutyId >= 0;
    // Edit / Delete act on a selected row; the board edits by dragging.
    const bool boardView = m_viewStack && m_viewStack->currentIndex() == 1;
    m_editButton->setVisible(m_isAdmin && !boardView);
    m_deleteButton->setVisible(m_isAdmin && !boardView);
    m_assignButton->setEnabled(editable);
    m_editButton->setEnabled(editable && hasDuty);
    m_deleteButton->setEnabled(editable && hasDuty);
    m_deleteScheduleButton->setEnabled(editable && m_datesWithDuties.contains(m_selectedDate));
    // On a combined row they act on the member's whole place this Sunday.
    const bool memberRow = m_selectedMemberId > 0;
    m_editButton->setText(memberRow ? tr("Edit Member") : tr("Edit"));
    m_deleteButton->setText(memberRow ? tr("Remove Member") : tr("Delete"));
    m_pastNotice->setVisible(m_selectedDate.isValid() && !selectedSundayEditable());
    updateCopyPasteState();
}

void ScheduleTab::updateCopyPasteState()
{
    m_copyButton->setEnabled(m_isAdmin && m_datesWithDuties.contains(m_selectedDate));
    m_pasteButton->setEnabled(m_isAdmin && selectedSundayEditable()
                              && m_copiedDate.isValid() && m_copiedDate != m_selectedDate);
    m_copiedLabel->setText(m_copiedDate.isValid()
        ? tr("Copied: %1").arg(formatSunday(m_copiedDate))
        : QString());
}

void ScheduleTab::copyScheduleClicked()
{
    if (!m_isAdmin || !m_datesWithDuties.contains(m_selectedDate)) {
        return;
    }
    m_copiedDate = m_selectedDate;
    updateCopyPasteState();
}

void ScheduleTab::pasteScheduleClicked()
{
    if (!m_isAdmin || !selectedSundayEditable() || !m_copiedDate.isValid() || m_copiedDate == m_selectedDate) {
        return;
    }
    const QDate fromDate = m_copiedDate;
    const QDate toDate = m_selectedDate;
    const QVector<Duty> source = dutiesOn(fromDate);
    const int sourceCount = source.size();
    if (sourceCount == 0) {
        MessageDialog::information(this, tr("Paste Schedule"),
            tr("%1 no longer has any duties to copy.").arg(formatSunday(fromDate)));
        m_copiedDate = QDate();
        updateCopyPasteState();
        return;
    }
    const QVector<Duty> existing = dutiesOn(toDate);
    const int existingCount = existing.size();

    bool replaceExisting = false;
    if (existingCount == 0) {
        const QString question = tr("Copy %1 duties from %2 onto %3?")
            .arg(sourceCount).arg(formatSunday(fromDate), formatSunday(toDate));
        if (MessageDialog::question(this, tr("Paste Schedule"), question) != QMessageBox::Yes) {
            return;
        }
    } else {
        MessageDialog box(MessageDialog::Kind::Question, tr("Paste Schedule"),
            tr("%1 already has %2 duties.").arg(formatSunday(toDate)).arg(existingCount), this);
        box.setInformativeText(tr("Add to them: keeps what's there and adds the copied duties (skipping any duty the same "
            "member already has).\n\nReplace them: deletes this Sunday's duties, including any "
            "time-off requests members sent for them, then pastes the copied schedule."));
        QPushButton *addButton = box.addButton(tr("Add to Them"), QDialogButtonBox::AcceptRole);
        QPushButton *replaceButton = box.addButton(tr("Replace Them"), QDialogButtonBox::DestructiveRole);
        box.addButton(QDialogButtonBox::Cancel);
        box.setDefaultButton(addButton);
        box.exec();
        if (box.clickedButton() == replaceButton) {
            replaceExisting = true;
        } else if (box.clickedButton() != addButton) {
            return;
        }
    }

    // As DutyController::copySchedule does it: with Add, a duty is skipped
    // when that Sunday already has the same duty for the same member (or
    // the same unfilled duty).
    int copied = 0;
    int skipped = 0;
    if (replaceExisting) {
        for (const Duty &duty : existing) {
            stageRemove(duty.id());
        }
    }
    for (const Duty &from : source) {
        const bool alreadyThere = !replaceExisting
            && std::any_of(existing.cbegin(), existing.cend(), [&from](const Duty &duty) {
                   return duty.dutyTypeId() == from.dutyTypeId()
                       && std::max(duty.memberId(), -1) == std::max(from.memberId(), -1);
               });
        if (alreadyThere) {
            ++skipped;
            continue;
        }
        Duty duty = from;
        duty.setServiceDate(toDate);
        stageAdd(duty);
        ++copied;
    }
    scheduleEdited();
    selectSunday(toDate);

    QString summary = tr("Pasted %1 duties onto %2.").arg(copied).arg(formatSunday(toDate));
    if (skipped > 0) {
        summary += tr("\nSkipped %1 already on that Sunday.").arg(skipped);
    }
    QStringList unavailable;
    const QSet<int> away = m_dutyController->membersAwayBetween(toDate, toDate).value(toDate);
    for (const Duty &duty : dutiesOn(toDate)) {
        const QString name = userFor(duty.memberId()).name();
        if (away.contains(duty.memberId()) && !name.isEmpty() && !unavailable.contains(name)) {
            unavailable.append(name);
        }
    }
    std::sort(unavailable.begin(), unavailable.end());
    if (!unavailable.isEmpty()) {
        summary += tr("\n\nHeads up: these members marked themselves unavailable that day:\n  %1")
            .arg(unavailable.join(QStringLiteral("\n  ")));
    }
    MessageDialog::information(this, tr("Paste Schedule"), summary);
}

QDate ScheduleTab::nearestSunday(const QDate &date)
{
    // QDate::dayOfWeek(): 1 = Monday ... 7 = Sunday.
    return date.addDays(7 - date.dayOfWeek());
}

void ScheduleTab::populateSundayList()
{
    m_sundayList->clear();

    // From what loadData read (with the unsaved edits): no queries here.
    m_datesWithDuties.clear();
    m_sundaySearchText.clear();
    for (const Duty &duty : std::as_const(m_duties)) {
        const QDate date = duty.serviceDate();
        m_datesWithDuties.insert(date);
        m_sundaySearchText[date].append(QStringList{
            sundaySearchText(date),
            dutyTypeFor(duty.dutyTypeId()).name(),
            userFor(duty.memberId()).name(),
        }.join(QLatin1Char(' ')).toLower());
    }

    const QDate today = QDate::currentDate();
    const QDate upcoming = nearestSunday(today);
    const QDate end = sundayListEnd(today);
    // Past Sundays that had a schedule come first, oldest at the top, so
    // what was served can still be looked at (and copied) from here.
    QVector<QDate> pastSundays;
    for (const QDate &date : std::as_const(m_datesWithDuties)) {
        if (date < upcoming) {
            pastSundays.append(date);
        }
    }
    std::sort(pastSundays.begin(), pastSundays.end());
    for (const QDate &sunday : std::as_const(pastSundays)) {
        auto *item = new QListWidgetItem(formatSunday(sunday), m_sundayList);
        item->setData(Qt::UserRole, sunday);
        applySundayItemStyle(item, false);
    }
    for (QDate sunday = upcoming; sunday <= end; sunday = sunday.addDays(7)) {
        auto *item = new QListWidgetItem(formatSunday(sunday), m_sundayList);
        item->setData(Qt::UserRole, sunday);
        applySundayItemStyle(item, false);
        if (!m_sundaySearchText.contains(sunday)) {
            m_sundaySearchText.insert(sunday, {sundaySearchText(sunday)});
        }
    }
    applySundayFilter();
}

void ScheduleTab::applySundayFilter()
{
    const QStringList terms = m_sundaySearch->text().toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    int visibleCount = 0;
    for (int i = 0; i < m_sundayList->count(); ++i) {
        QListWidgetItem *item = m_sundayList->item(i);
        bool matches = terms.isEmpty();
        for (const QString &text : m_sundaySearchText.value(item->data(Qt::UserRole).toDate())) {
            matches = matches || std::all_of(terms.cbegin(), terms.cend(),
                [&text](const QString &term) { return text.contains(term); });
        }
        item->setHidden(!matches);
        if (matches) {
            ++visibleCount;
        }
    }
    m_noSundayMatchLabel->setVisible(visibleCount == 0);
}

void ScheduleTab::sundaySearchChanged()
{
    applySundayFilter();

    // Keep the Duties panel in step with what's listed: if the selected
    // Sunday just got filtered out, jump to the first one that matches.
    QListWidgetItem *current = m_sundayList->currentItem();
    if (!current || current->isHidden()) {
        for (int i = 0; i < m_sundayList->count(); ++i) {
            if (!m_sundayList->item(i)->isHidden()) {
                m_sundayList->setCurrentRow(i);
                current = m_sundayList->item(i);
                break;
            }
        }
    }
    if (current && !current->isHidden()) {
        m_sundayList->scrollToItem(current, QAbstractItemView::PositionAtCenter);
    }
}

// Selection uses an explicit background/foreground override (applied in
// sundaySelectionChanged) rather than relying on the list's normal
// selection highlight, since a per-item color already set for the "has
// duties" tint would otherwise compete with -- and often hide --
// the native selection styling.
void ScheduleTab::applySundayItemStyle(QListWidgetItem *item, bool isSelected) const
{
    const QDate date = item->data(Qt::UserRole).toDate();
    const bool hasDuties = m_datesWithDuties.contains(date);

    QFont font = item->font();
    font.setBold(hasDuties || isSelected);
    item->setFont(font);

    const Theme theme = currentTheme();
    const bool isDark = isDarkTheme(theme);
    if (isSelected) {
        // Navy & Gold selects in gold (navy text), like its buttons.
        if (theme == Theme::Navy) {
            item->setBackground(QColor(0xd4, 0xa7, 0x2c));
            item->setForeground(QColor(0x0b, 0x1a, 0x33));
        } else {
            item->setBackground(isDark ? QColor(0x1f, 0x4a, 0x85) : QColor(0x14, 0x33, 0x5c));
            item->setForeground(QColor(Qt::white));
        }
    } else if (date < nearestSunday(QDate::currentDate())) {
        // Past: orange.
        item->setBackground(isDark ? QColor(0x3a, 0x22, 0x10) : QColor(0xfd, 0xec, 0xdc));
        item->setForeground(isDark ? QColor(0xf0, 0xa3, 0x5e) : QColor(0xb3, 0x54, 0x1e));
    } else if (hasDuties && date == nearestSunday(QDate::currentDate())) {
        // The upcoming Sunday, once it has duties: green.
        item->setBackground(isDark ? QColor(0x12, 0x30, 0x1c) : QColor(0xe3, 0xf4, 0xe8));
        item->setForeground(isDark ? QColor(0x6f, 0xcf, 0x8a) : QColor(0x1e, 0x7b, 0x3a));
    } else if (hasDuties) {
        item->setBackground(isDark ? QColor(0x2a, 0x22, 0x10) : QColor(0xfa, 0xf3, 0xe0));
        item->setForeground(isDark ? QColor(0xe0, 0xb8, 0x5a) : QColor(0x8a, 0x6a, 0x1a));
    } else {
        item->setBackground(QBrush());
        item->setForeground(QBrush());
    }
}

void ScheduleTab::restyleSundayItems()
{
    for (int i = 0; i < m_sundayList->count(); ++i) {
        QListWidgetItem *item = m_sundayList->item(i);
        applySundayItemStyle(item, item->data(Qt::UserRole).toDate() == m_selectedDate);
    }
}

void ScheduleTab::selectSunday(const QDate &date)
{
    for (int i = 0; i < m_sundayList->count(); ++i) {
        if (m_sundayList->item(i)->data(Qt::UserRole).toDate() == date) {
            m_sundayList->setCurrentRow(i);
            m_sundayList->scrollToItem(m_sundayList->item(i), QAbstractItemView::PositionAtCenter);
            return;
        }
    }
    if (m_sundayList->count() > 0) {
        m_sundayList->setCurrentRow(0);
    }
}

void ScheduleTab::sundaySelectionChanged(QListWidgetItem *current, QListWidgetItem *previous)
{
    if (previous) {
        applySundayItemStyle(previous, false);
    }
    if (!current) {
        return;
    }
    applySundayItemStyle(current, true);
    const QDate date = current->data(Qt::UserRole).toDate();
    if (date != m_selectedDate) {
        m_boardMonth = QDate(date.year(), date.month(), 1);
    }
    m_selectedDate = date;
    rebuildResults();
    updateActionState();
}

void ScheduleTab::rebuildResults()
{
    m_resultsList->clear();
    m_memberColumns.clear();
    m_dutyContents.clear();
    m_nameColumnWidth = 0;
    m_rowFixedWidth = 0;
    m_selectedDutyId = -1;
    m_selectedMemberId = -1;
    updateActionState();

    m_requestsByDuty.clear();
    if (m_isAdmin) {
        for (const NonAvailabilityRequest &request : requestsOn(m_selectedDate)) {
            m_requestsByDuty[request.dutyId()].append(request);
        }
    }
    if (m_viewStack && m_viewStack->currentIndex() == 1) {
        rebuildBoard();
        return;
    }

    const QVector<Duty> duties = dutiesOn(m_selectedDate);
    if (duties.isEmpty()) {
        auto *item = new QListWidgetItem(m_resultsList);
        item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
        m_resultsList->addItem(item);
        m_resultsList->setItemWidget(item, new QLabel(tr("No duties for this date."), m_resultsList));
        return;
    }
    m_dutyColumnWidth = 0;
    for (const Duty &duty : duties) {
        QLabel *probe = makeDutyPill(dutyTypeFor(duty.dutyTypeId()).iconAndName(), m_resultsList);
        m_dutyColumnWidth = std::max(m_dutyColumnWidth, probe->minimumWidth());
        delete probe;
    }

    if (!m_combineCheck->isChecked()) {
        for (const Duty &duty : duties) {
            auto *item = new QListWidgetItem(m_resultsList);
            item->setData(Qt::UserRole, duty.id());
            m_resultsList->addItem(item);
            setRowWidget(m_resultsList, item, buildRow(duty));
        }
        finishRows();
        return;
    }

    // Combined: a row per member, in the order they first appear. Unfilled
    // duties (or ones whose member was deleted) stay as their own rows.
    QVector<int> memberOrder;
    QHash<int, QVector<Duty>> byMember;
    for (const Duty &duty : duties) {
        const int key = duty.memberId() > 0 && userFor(duty.memberId()).id() >= 0
            ? duty.memberId() : -duty.id() - 1;
        if (!byMember.contains(key)) {
            memberOrder.append(key);
        }
        byMember[key].append(duty);
    }
    for (int key : std::as_const(memberOrder)) {
        const QVector<Duty> &memberDuties = byMember[key];
        auto *item = new QListWidgetItem(m_resultsList);
        item->setData(Qt::UserRole, memberDuties.first().id());
        m_resultsList->addItem(item);
        if (key < 0) {
            setRowWidget(m_resultsList, item, buildRow(memberDuties.first()));
            continue;
        }
        item->setData(Qt::UserRole + 1, key);
        setRowWidget(m_resultsList, item, buildMemberRow(userFor(key), memberDuties));
    }
    finishRows();
}

void ScheduleTab::finishRows()
{
    // How wide each row is besides its name column (taken while the name
    // columns are at their minimum), side by side and stacked, so
    // fitMemberColumns knows what's left in each arrangement.
    const bool wasStacked = m_rowsStacked;
    auto measure = [this](bool stacked) {
        setRowsStacked(stacked);
        int fixed = 0;
        for (int i = 0; i < m_resultsList->count(); ++i) {
            QWidget *row = m_resultsList->itemWidget(m_resultsList->item(i));
            if (row && row->layout()) {
                row->layout()->activate();
                fixed = std::max(fixed, row->minimumSizeHint().width() - kMinNameWidth);
            }
        }
        return fixed;
    };
    m_rowFixedWidth = measure(false);
    m_rowFixedWidthStacked = std::min(m_rowFixedWidth, measure(true));
    setRowsStacked(wasStacked);
    // The list never gets narrower than a stacked row with the shortest
    // name column, so the window stops shrinking before anything is cut off.
    const int scrollBar = m_resultsList->style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    m_resultsList->setMinimumWidth(m_rowFixedWidthStacked + kMinNameWidth + 2 * m_resultsList->frameWidth() + scrollBar + 2);
    fitMemberColumns();
}

void ScheduleTab::assignClicked()
{
    if (!m_isAdmin || !selectedSundayEditable()) {
        return;
    }
    AssignDutyDialog dialog(Duty(), m_selectedDate, m_userList, m_dutyTypeController, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const Duty newDuty = dialog.duty();
    if (!DutyController::isEditableDate(newDuty.serviceDate())) {
        MessageDialog::critical(this, tr("Assign Duty"), tr("This Sunday has passed, so its schedule can't be changed."));
        return;
    }
    stageAdd(newDuty);
    scheduleEdited();
}

void ScheduleTab::editClicked()
{
    if (!m_isAdmin || !selectedSundayEditable() || m_selectedDutyId < 0) {
        return;
    }
    if (m_selectedMemberId > 0) {
        editMemberOnSchedule(m_selectedMemberId);
        return;
    }
    editDuty(m_selectedDutyId);
}

void ScheduleTab::editDuty(int dutyId)
{
    if (!m_isAdmin || !selectedSundayEditable()) {
        return;
    }
    const Duty existing = dutyFor(dutyId);
    if (existing.id() < 0 || !DutyController::isEditableDate(existing.serviceDate())) {
        return;
    }
    AssignDutyDialog dialog(existing, existing.serviceDate(), m_userList, m_dutyTypeController, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    Duty updated = dialog.duty();
    updated.setId(existing.id());
    if (!DutyController::isEditableDate(updated.serviceDate())) {
        MessageDialog::critical(this, tr("Edit Duty"), tr("This Sunday has passed, so its schedule can't be changed."));
        return;
    }
    stageUpdate(updated);
    scheduleEdited();
}

void ScheduleTab::deleteClicked()
{
    if (!m_isAdmin || !selectedSundayEditable() || m_selectedDutyId < 0) {
        return;
    }
    if (m_selectedMemberId > 0) {
        QVector<int> dutyIds;
        for (const Duty &duty : dutiesOn(m_selectedDate)) {
            if (duty.memberId() == m_selectedMemberId) {
                dutyIds.append(duty.id());
            }
        }
        const QString name = userFor(m_selectedMemberId).name();
        const QString question = tr("Remove %1 from this Sunday? This deletes their %2 duties.")
            .arg(name).arg(dutyIds.size());
        if (MessageDialog::question(this, tr("Remove Member"), question) != QMessageBox::Yes) {
            return;
        }
        for (int dutyId : std::as_const(dutyIds)) {
            stageRemove(dutyId);
        }
        scheduleEdited();
        return;
    }
    if (MessageDialog::question(this, tr("Delete Duty"), tr("Delete this duty?"))
        != QMessageBox::Yes) {
        return;
    }
    stageRemove(m_selectedDutyId);
    scheduleEdited();
}

void ScheduleTab::memberDoubleClicked(QListWidgetItem *item)
{
    if (!item) {
        return;
    }
    const int dutyId = item->data(Qt::UserRole).toInt();
    const Duty duty = dutyFor(dutyId);
    if (duty.id() < 0) {
        return;
    }
    if (duty.memberId() <= 0) {
        if (m_isAdmin && selectedSundayEditable()) {
            editClicked(); // an unfilled duty: pick someone for it
        }
        return;
    }
    const User user = userFor(duty.memberId());
    if (user.id() < 0) {
        return;
    }

    // Their part in a Sunday (the selected one to begin with), with the way
    // into editing it (for an Admin on an upcoming Sunday) or into their
    // full history.
    const Team team = user.teamId() > 0 ? m_teamController->teamById(user.teamId()) : Team();
    const QHash<QDate, MemberSundayDialog::DayState> memberSundays = memberSundayStates(user.id());
    QDate date = m_selectedDate;
    // The summary, the full history ("All Duties..." / "Back") and the
    // summary for another Sunday picked on its strip lead to each other
    // until one of them is closed or Edit is chosen.
    for (;;) {
        const QVector<Duty> duties = dutiesOn(date);
        const bool hasDuty = std::any_of(duties.cbegin(), duties.cend(), [&user](const Duty &d) {
            return d.memberId() == user.id();
        });
        const bool markedAway = AvailabilityController().isMarked(user.id(), date);
        const bool canEdit = m_isAdmin && DutyController::isEditableDate(date) && hasDuty;
        MemberSundayDialog dialog(user, team, date, duties, markedAway, memberSundays, canEdit,
                                  m_userController, m_dutyTypeController, this);
        dialog.exec();
        if (dialog.sundayRequested().isValid()) {
            date = dialog.sundayRequested();
            continue;
        }
        if (dialog.editRequested()) {
            // Editing works on the selected Sunday; an editable one is
            // always in the list.
            if (date != m_selectedDate) {
                selectSunday(date);
            }
            editMemberOnSchedule(user.id());
            return;
        }
        if (!dialog.allDutiesRequested()) {
            return;
        }
        MemberStatsDialog stats(user, m_dutyController->allDutiesForMember(user.id()), m_dutyTypeController,
                                this, true);
        stats.exec();
        if (!stats.backRequested()) {
            return;
        }
    }
}

QHash<QDate, MemberSundayDialog::DayState> ScheduleTab::memberSundayStates(int userId) const
{
    using State = MemberSundayDialog::DayState;
    // Same order as the mobile Time off strip: away beats a pending
    // request, which beats a duty.
    QHash<QDate, State> states;
    const auto raise = [&states](const QDate &date, State state) {
        if (date.isValid() && static_cast<int>(state) > static_cast<int>(states.value(date, State::Free))) {
            states[date] = state;
        }
    };

    // The duties they serve.
    QHash<int, QDate> dutyDates;
    for (const Duty &duty : m_dutyController->allDutiesForMember(userId)) {
        dutyDates.insert(duty.id(), duty.serviceDate());
        raise(duty.serviceDate(), State::OnDuty);
    }
    for (const NonAvailabilityRequest &request : m_requestController->listForUser(userId)) {
        if (request.status() == RequestStatus::Denied) {
            continue;
        }
        // An approved request has taken them off the duty, so it may no
        // longer be among theirs.
        const QDate date = dutyDates.contains(request.dutyId())
            ? dutyDates.value(request.dutyId())
            : m_dutyController->dutyById(request.dutyId()).serviceDate();
        raise(date, request.status() == RequestStatus::Approved ? State::Away : State::Pending);
    }
    for (const AvailabilityMark &mark : AvailabilityController().listForUser(userId)) {
        raise(mark.date(), State::Away);
    }
    return states;
}

void ScheduleTab::editMemberOnSchedule(int memberId)
{
    QVector<Duty> current;
    if (!m_isAdmin || !selectedSundayEditable()) {
        return;
    }
    for (const Duty &duty : dutiesOn(m_selectedDate)) {
        if (duty.memberId() == memberId) {
            current.append(duty);
        }
    }
    if (current.isEmpty()) {
        return;
    }
    AddToScheduleDialog dialog(m_selectedDate, m_userList, m_dutyTypeController, this, current);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    // Keep duties still wanted (updating notes
    // unless they differ per duty and were left alone), remove the ones
    // taken off, add the new ones.
    const QVector<Duty> wanted = dialog.duties();
    const bool keepNotes = dialog.keepsEachNotes();
    for (const Duty &existing : std::as_const(current)) {
        const auto match = std::find_if(wanted.cbegin(), wanted.cend(), [&existing](const Duty &duty) {
            return duty.dutyTypeId() == existing.dutyTypeId();
        });
        if (match == wanted.cend()) {
            stageRemove(existing.id());
            continue;
        }
        Duty updated = existing;
        if (!keepNotes) {
            updated.setNotes(match->notes());
        }
        if (updated.notes() != existing.notes()) {
            stageUpdate(updated);
        }
    }
    for (const Duty &duty : wanted) {
        const bool alreadyThere = std::any_of(current.cbegin(), current.cend(), [&duty](const Duty &existing) {
            return existing.dutyTypeId() == duty.dutyTypeId();
        });
        if (!alreadyThere) {
            stageAdd(duty);
        }
    }
    scheduleEdited();
}

void ScheduleTab::refresh()
{
    const QDate previouslySelected = m_selectedDate;
    loadData();
    populateSundayList();
    selectSunday(previouslySelected);
    updateCopyPasteState();
    reloadRequests();
}

void ScheduleTab::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    reloadRequests();
}

void ScheduleTab::reloadRequests()
{
    const QVector<NonAvailabilityRequest> pending = m_isAdmin
        ? m_requestController->listPending() : QVector<NonAvailabilityRequest>();
    const auto ids = [](const QVector<NonAvailabilityRequest> &requests) {
        QVector<int> result;
        for (const NonAvailabilityRequest &request : requests) {
            result.append(request.id());
        }
        return result;
    };
    const bool changed = ids(pending) != ids(m_pendingRequests);
    m_pendingRequests = pending;
    const bool wantVisible = m_isAdmin && !pending.isEmpty();
    if (!changed && m_requestsBox->isVisibleTo(this) == wantVisible) {
        return;
    }
    if (changed) {
        m_requestsByDate.clear();
    }
    rebuildRequestsPanel();
    // A new request may be against the Sunday on screen.
    if (changed && m_isAdmin && m_selectedDate.isValid()) {
        rebuildResults();
    }
}

void ScheduleTab::rebuildRequestsPanel()
{
    // deleteLater: this can run from inside a card's own Approve/Deny click.
    while (QLayoutItem *item = m_requestsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    m_requestsBox->setVisible(m_isAdmin && !m_pendingRequests.isEmpty());
    m_requestsBox->setTitle(tr("Absence Requests (%1)").arg(m_pendingRequests.size()));
    for (const NonAvailabilityRequest &request : std::as_const(m_pendingRequests)) {
        m_requestsLayout->addWidget(buildRequestCard(request));
    }
    m_requestsLayout->addStretch();
}

// Who asked, for which duty and Sunday, their reason and when they sent
// it, with Approve / Deny and a way to open that Sunday.
QWidget *ScheduleTab::buildRequestCard(const NonAvailabilityRequest &request)
{
    const User member = userFor(request.userId());
    const Duty duty = dutyFor(request.dutyId());
    const QString dutyName = dutyTypeFor(duty.dutyTypeId()).iconAndName();

    auto *card = new QFrame;
    card->setObjectName(QStringLiteral("requestCard"));
    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(12);
    layout->addWidget(MemberBadge::make(member.name(), member.color(), 32, card), 0, Qt::AlignTop);

    auto *text = new QVBoxLayout;
    text->setSpacing(2);
    auto *who = new QLabel(tr("%1 asked to be absent").arg(member.name()), card);
    who->setObjectName(QStringLiteral("dutyMemberName"));
    text->addWidget(who);
    QString role;
    if (duty.memberId() == request.userId()) {
        role = tr("serving");
    } else {
        role = tr("no longer on this duty");
    }
    auto *what = new QLabel(QStringLiteral("%1 (%2) · %3").arg(dutyName, role, formatSunday(duty.serviceDate())), card);
    what->setObjectName(QStringLiteral("accentLabel"));
    text->addWidget(what);
    auto *reason = new QLabel(QStringLiteral("“%1”").arg(request.message()), card);
    reason->setWordWrap(true);
    reason->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text->addWidget(reason);
    if (request.createdAt().isValid()) {
        auto *sent = new QLabel(tr("Sent %1").arg(
            QLocale().toString(request.createdAt().toLocalTime(), QStringLiteral("ddd d MMM, HH:mm"))), card);
        sent->setObjectName(QStringLiteral("dutyCaption"));
        text->addWidget(sent);
    }
    layout->addLayout(text, 1);

    const int requestId = request.id();
    const QDate date = duty.serviceDate();
    auto *buttons = new QVBoxLayout;
    buttons->setSpacing(6);
    auto *approve = new QPushButton(tr("Approve"), card);
    approve->setToolTip(tr("Take them off this duty, leaving it for you to fill"));
    connect(approve, &QPushButton::clicked, this, [this, requestId] { approveRequest(requestId); });
    auto *deny = new QPushButton(tr("Deny"), card);
    deny->setObjectName(QStringLiteral("dangerButton"));
    deny->setToolTip(tr("Keep them on this duty"));
    connect(deny, &QPushButton::clicked, this, [this, requestId] { denyRequest(requestId); });
    auto *show = new QToolButton(card);
    show->setObjectName(QStringLiteral("dutyEditButton"));
    show->setText(tr("Show Sunday"));
    show->setCursor(Qt::PointingHandCursor);
    connect(show, &QToolButton::clicked, this, [this, date] { selectSunday(date); });
    buttons->addWidget(approve);
    buttons->addWidget(deny);
    buttons->addWidget(show);
    buttons->addStretch();
    layout->addLayout(buttons);
    return card;
}

void ScheduleTab::approveRequest(int requestId)
{
    if (!m_isAdmin) {
        return;
    }
    const auto it = std::find_if(m_pendingRequests.cbegin(), m_pendingRequests.cend(),
        [requestId](const NonAvailabilityRequest &request) { return request.id() == requestId; });
    if (it == m_pendingRequests.cend()) {
        return;
    }
    const NonAvailabilityRequest request = *it;
    // Approving changes the duty in the database, so the edits made here
    // go in first.
    if (!saveChanges()) {
        return;
    }
    const Duty duty = dutyFor(request.dutyId());
    const QString name = userFor(request.userId()).name();
    const QString dutyName = dutyTypeFor(duty.dutyTypeId()).name();
    const QString date = formatSunday(duty.serviceDate());

    QString effect;
    if (duty.memberId() == request.userId()) {
        effect = tr("%1 will be taken off %2 on %3. The duty will be left for you to fill.")
                     .arg(name, dutyName, date);
    } else {
        effect = tr("%1 is no longer on %2 on %3, so the schedule won't change.").arg(name, dutyName, date);
    }
    effect += QStringLiteral("\n\n") + tr("They'll see in the app that their request was approved.");
    if (MessageDialog::question(this, tr("Approve Absence"), effect) != QMessageBox::Yes) {
        return;
    }
    // Emits requestsChanged, which refreshes this tab (the card goes away
    // and the duty row shows the change).
    if (!m_requestController->approve(requestId, m_adminId)) {
        MessageDialog::critical(this, tr("Approve Absence"), m_requestController->lastError());
        reloadRequests();
        return;
    }

    const Duty after = dutyFor(duty.id());
    if (after.id() >= 0 && after.memberId() <= 0
        && MessageDialog::question(this, tr("Approve Absence"),
               tr("Nobody is serving %1 on %2 now. Pick someone for it?").arg(dutyName, date)) == QMessageBox::Yes) {
        selectSunday(after.serviceDate());
        editDuty(after.id());
    }
}

void ScheduleTab::denyRequest(int requestId)
{
    if (!m_isAdmin) {
        return;
    }
    const auto it = std::find_if(m_pendingRequests.cbegin(), m_pendingRequests.cend(),
        [requestId](const NonAvailabilityRequest &request) { return request.id() == requestId; });
    if (it == m_pendingRequests.cend()) {
        return;
    }
    const Duty duty = dutyFor(it->dutyId());
    const QString name = userFor(it->userId()).name();
    const QString question = tr("Deny %1's request to be absent from %2 on %3? They stay on the duty and "
                                "will see the answer in the app.")
        .arg(name, dutyTypeFor(duty.dutyTypeId()).name(), formatSunday(duty.serviceDate()));
    if (MessageDialog::question(this, tr("Deny Absence"), question) != QMessageBox::Yes) {
        return;
    }
    if (!m_requestController->deny(requestId, m_adminId)) {
        MessageDialog::critical(this, tr("Deny Absence"), m_requestController->lastError());
        reloadRequests();
    }
}

void ScheduleTab::setBoardView(bool board)
{
    m_listViewButton->setChecked(!board);
    m_boardViewButton->setChecked(board);
    m_combineCheck->setVisible(!board);
    QSettings settings(QString::fromLatin1(kSettingsOrg), QString::fromLatin1(kSettingsApp));
    settings.setValue(QString::fromLatin1(kBoardViewKey), board);
    if (m_viewStack->currentIndex() == (board ? 1 : 0)) {
        return;
    }
    m_viewStack->setCurrentIndex(board ? 1 : 0);
    if (m_selectedDate.isValid()) {
        rebuildResults();
    }
    updateActionState();
}

void ScheduleTab::rebuildBoard()
{
    // The month on show: every Sunday in it, as rows.
    if (!m_boardMonth.isValid()) {
        m_boardMonth = QDate(m_selectedDate.year(), m_selectedDate.month(), 1);
    }
    QVector<QDate> sundays;
    for (QDate sunday = nearestSunday(m_boardMonth); sunday.month() == m_boardMonth.month(); sunday = sunday.addDays(7)) {
        sundays.append(sunday);
    }
    m_monthLabel->setText(QLocale().toString(m_boardMonth, QStringLiteral("MMMM yyyy")));

    const int scrollPosition = m_boardShownMonth == m_boardMonth ? m_boardScroll->verticalScrollBar()->value() : 0;
    const int scrollPositionX = m_boardShownMonth == m_boardMonth ? m_boardScroll->horizontalScrollBar()->value() : 0;
    m_boardShownMonth = m_boardMonth;

    const QHash<int, User> &users = m_users;
    const QHash<int, DutyType> &dutyTypes = m_dutyTypes;
    const QVector<DutyType> &allDutyTypes = m_dutyTypeList;
    const QHash<QDate, QSet<int>> away = awayInMonth(m_boardMonth);

    QVector<BoardDuty> boardDuties;
    QHash<int, int> dutyCounts;
    for (const QDate &sunday : std::as_const(sundays)) {
        // Absence requests (Admin only) for this Sunday's duties.
        QHash<int, QVector<NonAvailabilityRequest>> requestsByDuty;
        if (m_isAdmin) {
            for (const NonAvailabilityRequest &request : requestsOn(sunday)) {
                requestsByDuty[request.dutyId()].append(request);
            }
        }
        const QSet<int> awayThatDay = away.value(sunday);
        for (const Duty &duty : dutiesOn(sunday)) {
            const DutyType dutyType = dutyTypes.value(duty.dutyTypeId());
            BoardDuty item;
            item.dutyId = duty.id();
            item.serviceDate = sunday;
            item.dutyTypeId = duty.dutyTypeId();
            item.dutyTypeName = dutyType.name();
            item.dutyTypeIcon = dutyType.icon();
            item.notes = duty.notes();
            // An absence request (reason on hover) outranks a general
            // "away" mark.
            const auto tagFor = [&](int userId, QString *tag, QString *toolTip) {
                for (const NonAvailabilityRequest &request : requestsByDuty.value(duty.id())) {
                    if (request.userId() == userId && request.status() != RequestStatus::Denied) {
                        const bool approved = request.status() == RequestStatus::Approved;
                        *tag = approved ? tr("Absence approved") : tr("Asked to be absent");
                        *toolTip = tr("Reason: %1").arg(request.message());
                        return;
                    }
                }
                if (awayThatDay.contains(userId)) {
                    *tag = tr("Away");
                    *toolTip = tr("%1 marked this Sunday as a day they won't be there.").arg(users.value(userId).name());
                }
            };
            if (users.contains(duty.memberId())) {
                const User member = users.value(duty.memberId());
                item.memberId = member.id();
                item.memberName = member.name();
                item.memberColor = member.color();
                tagFor(member.id(), &item.memberTag, &item.memberTagToolTip);
                ++dutyCounts[member.id()];
            }
            item.changed = m_pendingAdds.contains(duty.id()) || m_pendingUpdates.contains(duty.id());
            boardDuties.append(item);
        }
    }

    // Upcoming Sundays take drags; passed ones stay as they were.
    const bool editable = m_isAdmin && DutyController::isEditableDate(sundays.last());
    m_board->setEditable(m_isAdmin, QDate::currentDate());
    m_board->setHighlightedDate(m_selectedDate);
    m_board->setSchedule(sundays, allDutyTypes, boardDuties);

    m_palette->setVisible(editable);
    if (editable) {
        QVector<MemberPalette::Entry> members;
        for (const User &user : m_userList) {
            const int count = dutyCounts.value(user.id());
            members.append({user.id(), user.name(), user.color(),
                            count > 0 ? tr("%n this month", nullptr, count) : tr("Not on yet this month")});
        }
        std::sort(members.begin(), members.end(), [](const MemberPalette::Entry &a, const MemberPalette::Entry &b) {
            return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
        });
        m_palette->setMembers(members);
    }

    // The grid is laid out on the next pass, so restore the scroll then.
    QTimer::singleShot(0, this, [this, scrollPosition, scrollPositionX] {
        m_boardScroll->verticalScrollBar()->setValue(scrollPosition);
        m_boardScroll->horizontalScrollBar()->setValue(scrollPositionX);
    });
}

void ScheduleTab::showBoardMonth(int monthsFromShown)
{
    m_boardMonth = m_boardMonth.addMonths(monthsFromShown);
    rebuildBoard();
}

void ScheduleTab::boardAddRequested(const QDate &date, int dutyTypeId, int memberId, int fromDutyId, int fromSlot)
{
    Q_UNUSED(fromSlot);
    if (!m_isAdmin || !DutyController::isEditableDate(date)) {
        return;
    }
    const QVector<Duty> duties = dutiesOn(date);
    const bool alreadyServing = std::any_of(duties.cbegin(), duties.cend(), [dutyTypeId, memberId](const Duty &duty) {
        return duty.dutyTypeId() == dutyTypeId && duty.memberId() == memberId;
    });
    if (alreadyServing) {
        MessageDialog::information(this, tr("Assign Duty"), tr("%1 already has %2 on this Sunday.")
            .arg(userFor(memberId).name(), dutyTypeFor(dutyTypeId).name()));
        return;
    }

    Duty source = fromDutyId > 0 ? dutyFor(fromDutyId) : Duty();
    if (source.id() > 0 && !DutyController::isEditableDate(source.serviceDate())) {
        return;
    }
    if (source.id() > 0) {
        // Dragged off another duty: the whole duty moves (to this duty and
        // Sunday), notes with it.
        source.setDutyTypeId(dutyTypeId);
        source.setServiceDate(date);
        stageUpdate(source);
    } else {
        // Fills a duty of this type that has nobody serving, if there is
        // one, rather than adding another.
        const auto unfilled = std::find_if(duties.cbegin(), duties.cend(), [dutyTypeId](const Duty &duty) {
            return duty.dutyTypeId() == dutyTypeId && duty.memberId() <= 0;
        });
        if (unfilled != duties.cend()) {
            Duty filled = *unfilled;
            filled.setMemberId(memberId);
            stageUpdate(filled);
        } else {
            Duty duty;
            duty.setDutyTypeId(dutyTypeId);
            duty.setServiceDate(date);
            duty.setMemberId(memberId);
            stageAdd(duty);
        }
    }
    scheduleEdited();
}

void ScheduleTab::boardSlotDropRequested(int dutyId, int slot, int memberId, int fromDutyId, int fromSlot)
{
    Q_UNUSED(slot);
    Q_UNUSED(fromSlot);
    if (!m_isAdmin || fromDutyId == dutyId) {
        return;
    }
    Duty target = dutyFor(dutyId);
    if (target.id() < 0 || !DutyController::isEditableDate(target.serviceDate())) {
        return;
    }
    Duty source = fromDutyId > 0 ? dutyFor(fromDutyId) : Duty();
    if (source.id() > 0 && !DutyController::isEditableDate(source.serviceDate())) {
        return;
    }

    // Someone can't have the same duty twice on one Sunday.
    const auto servesElsewhere = [this](const Duty &on, int member, int skipId) {
        if (member <= 0) {
            return false;
        }
        const QVector<Duty> duties = dutiesOn(on.serviceDate());
        return std::any_of(duties.cbegin(), duties.cend(), [&](const Duty &duty) {
            return duty.id() != on.id() && duty.id() != skipId && duty.dutyTypeId() == on.dutyTypeId()
                && duty.memberId() == member;
        });
    };
    const QString title = tr("Edit Duty");
    if (servesElsewhere(target, memberId, source.id())) {
        MessageDialog::information(this, title, tr("%1 already has %2 on this Sunday.")
            .arg(userFor(memberId).name(), dutyTypeFor(target.dutyTypeId()).name()));
        return;
    }

    // Whoever had the duty swaps into the one the member came from (or,
    // from the members list, just steps aside).
    const int displaced = target.memberId();
    if (source.id() > 0 && servesElsewhere(source, displaced, target.id())) {
        MessageDialog::information(this, title, tr("%1 already has %2 on that Sunday.")
            .arg(userFor(displaced).name(), dutyTypeFor(source.dutyTypeId()).name()));
        return;
    }
    target.setMemberId(memberId);
    stageUpdate(target);
    if (source.id() > 0) {
        if (displaced > 0) {
            source.setMemberId(displaced);
            stageUpdate(source);
        } else {
            // Left with nobody on it, the duty goes.
            stageRemove(source.id());
        }
    }
    scheduleEdited();
}

void ScheduleTab::boardRemoveRequested(int dutyId, int slot)
{
    Q_UNUSED(slot);
    if (!m_isAdmin) {
        return;
    }
    const Duty duty = dutyFor(dutyId);
    if (duty.id() < 0 || !DutyController::isEditableDate(duty.serviceDate())) {
        return;
    }
    stageRemove(duty.id());
    scheduleEdited();
}

void ScheduleTab::deleteScheduleClicked()
{
    if (!m_isAdmin || !selectedSundayEditable() || !m_datesWithDuties.contains(m_selectedDate)) {
        return;
    }
    const QVector<Duty> duties = dutiesOn(m_selectedDate);
    const QString question = tr("Delete all %1 duties on %2? Once saved, any time-off requests members sent for "
                                "them are deleted too.")
        .arg(duties.size()).arg(formatSunday(m_selectedDate));
    if (MessageDialog::question(this, tr("Delete Schedule"), question) != QMessageBox::Yes) {
        return;
    }
    for (const Duty &duty : duties) {
        stageRemove(duty.id());
    }
    if (m_copiedDate == m_selectedDate) {
        m_copiedDate = QDate();
    }
    scheduleEdited();
}

void ScheduleTab::aiFillClicked()
{
    if (!m_isAdmin) {
        return;
    }
    // The dialog reads the schedule from the database, so it has to see
    // the edits made here.
    if (!saveChanges()) {
        return;
    }
    AiFillDialog dialog(m_dutyController, m_dutyTypeController, m_userController, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QVector<Duty> duties = dialog.duties();
    int added = 0;
    for (const Duty &duty : duties) {
        if (DutyController::isEditableDate(duty.serviceDate())) {
            stageAdd(duty);
            ++added;
        }
    }
    scheduleEdited();
    selectSunday(duties.isEmpty() ? m_selectedDate : duties.first().serviceDate());

    QString summary = tr("Added %n duty(s) to the schedule. Save Changes keeps them; Discard takes them back off.",
                         nullptr, added);
    if (added < duties.size()) {
        summary += tr("\n\n%n couldn't be added: their Sunday has passed.", nullptr, duties.size() - added);
    }
    MessageDialog::information(this, tr("Fill with AI"), summary);
}

// --- Unsaved edits ---------------------------------------------------------

namespace
{
    bool sameDuty(const Duty &a, const Duty &b)
    {
        return a.id() == b.id() && a.dutyTypeId() == b.dutyTypeId() && a.serviceDate() == b.serviceDate()
            && std::max(a.memberId(), -1) == std::max(b.memberId(), -1)
            && std::max(a.supportMemberId(), -1) == std::max(b.supportMemberId(), -1)
            && a.notes() == b.notes();
    }
}

void ScheduleTab::loadData()
{
    m_userList = m_userController->allUsers();
    m_users.clear();
    for (const User &user : std::as_const(m_userList)) {
        m_users.insert(user.id(), user);
    }
    m_dutyTypeList = m_dutyTypeController->allDutyTypes();
    m_dutyTypes.clear();
    for (const DutyType &dutyType : std::as_const(m_dutyTypeList)) {
        m_dutyTypes.insert(dutyType.id(), dutyType);
    }
    m_savedDuties.clear();
    for (const Duty &duty : m_dutyController->allDuties()) {
        m_savedDuties.insert(duty.id(), duty);
    }
    m_requestsByDate.clear();
    m_awayByMonth.clear();

    // Unsaved edits stay on top, except those to duties that someone else
    // has deleted in the meantime.
    for (auto it = m_pendingUpdates.begin(); it != m_pendingUpdates.end();) {
        it = m_savedDuties.contains(it.key()) ? std::next(it) : m_pendingUpdates.erase(it);
    }
    for (auto it = m_pendingRemovals.begin(); it != m_pendingRemovals.end();) {
        it = m_savedDuties.contains(*it) ? std::next(it) : m_pendingRemovals.erase(it);
    }
    rebuildWorkingCopy();
    updateUnsavedState();
}

void ScheduleTab::rebuildWorkingCopy()
{
    m_duties = m_savedDuties;
    for (int id : std::as_const(m_pendingRemovals)) {
        m_duties.remove(id);
    }
    for (const Duty &duty : std::as_const(m_pendingUpdates)) {
        m_duties.insert(duty.id(), duty);
    }
    for (const Duty &duty : std::as_const(m_pendingAdds)) {
        m_duties.insert(duty.id(), duty);
    }
}

Duty ScheduleTab::dutyFor(int id) const
{
    // A duty removed but not yet saved is still found (e.g. for an absence
    // request filed against it).
    return m_duties.contains(id) ? m_duties.value(id) : m_savedDuties.value(id);
}

QVector<Duty> ScheduleTab::dutiesOn(const QDate &date) const
{
    QVector<Duty> duties;
    for (const Duty &duty : m_duties) {
        if (duty.serviceDate() == date) {
            duties.append(duty);
        }
    }
    // As DutyController::dutiesForDate orders them.
    std::sort(duties.begin(), duties.end(), [](const Duty &a, const Duty &b) {
        return a.dutyTypeId() != b.dutyTypeId() ? a.dutyTypeId() < b.dutyTypeId() : a.id() < b.id();
    });
    return duties;
}

User ScheduleTab::userFor(int id) const
{
    return id > 0 ? m_users.value(id) : User();
}

DutyType ScheduleTab::dutyTypeFor(int id) const
{
    return m_dutyTypes.value(id);
}

QVector<NonAvailabilityRequest> ScheduleTab::requestsOn(const QDate &date) const
{
    if (!m_requestsByDate.contains(date)) {
        m_requestsByDate.insert(date, m_requestController->listForDate(date));
    }
    return m_requestsByDate.value(date);
}

QHash<QDate, QSet<int>> ScheduleTab::awayInMonth(const QDate &month) const
{
    if (!m_awayByMonth.contains(month)) {
        m_awayByMonth.insert(month, m_dutyController->membersAwayBetween(month, month.addMonths(1).addDays(-1)));
    }
    return m_awayByMonth.value(month);
}

void ScheduleTab::stageAdd(Duty duty)
{
    duty.setId(m_nextDraftId++);
    m_pendingAdds.insert(duty.id(), duty);
    m_duties.insert(duty.id(), duty);
}

void ScheduleTab::stageUpdate(const Duty &duty)
{
    if (duty.id() >= kFirstDraftId) {
        m_pendingAdds.insert(duty.id(), duty);
    } else if (sameDuty(duty, m_savedDuties.value(duty.id()))) {
        // Changed back to how it's saved.
        m_pendingUpdates.remove(duty.id());
    } else {
        m_pendingUpdates.insert(duty.id(), duty);
    }
    m_duties.insert(duty.id(), duty);
}

void ScheduleTab::stageRemove(int id)
{
    if (id >= kFirstDraftId) {
        m_pendingAdds.remove(id);
    } else {
        m_pendingUpdates.remove(id);
        m_pendingRemovals.insert(id);
    }
    m_duties.remove(id);
}

void ScheduleTab::scheduleEdited()
{
    populateSundayList();
    selectSunday(m_selectedDate);
    updateUnsavedState();
}

bool ScheduleTab::hasUnsavedChanges() const
{
    return !m_pendingAdds.isEmpty() || !m_pendingUpdates.isEmpty() || !m_pendingRemovals.isEmpty();
}

void ScheduleTab::updateUnsavedState()
{
    if (!m_saveButton) {
        return;
    }
    const int count = int(m_pendingAdds.size() + m_pendingUpdates.size() + m_pendingRemovals.size());
    m_saveButton->setVisible(m_isAdmin);
    m_discardButton->setVisible(m_isAdmin);
    m_saveButton->setEnabled(count > 0);
    m_discardButton->setEnabled(count > 0);
    m_unsavedLabel->setVisible(m_isAdmin && count > 0);
    m_unsavedLabel->setText(tr("%n unsaved change(s)", nullptr, count));
}

bool ScheduleTab::saveChanges()
{
    if (!hasUnsavedChanges()) {
        return true;
    }
    QVector<Duty> added = m_pendingAdds.values();
    // In the order they were made.
    std::sort(added.begin(), added.end(), [](const Duty &a, const Duty &b) { return a.id() < b.id(); });
    const QVector<Duty> updated = m_pendingUpdates.values();
    const QVector<int> removed = m_pendingRemovals.values();

    // Cleared first: a successful save emits dutiesChanged, whose refresh
    // must not lay these edits over the saved schedule a second time.
    const QHash<int, Duty> pendingAdds = std::exchange(m_pendingAdds, {});
    const QHash<int, Duty> pendingUpdates = std::exchange(m_pendingUpdates, {});
    const QSet<int> pendingRemovals = std::exchange(m_pendingRemovals, {});
    if (m_dutyController->saveChanges(added, updated, removed)) {
        updateUnsavedState();
        return true;
    }

    m_pendingAdds = pendingAdds;
    m_pendingUpdates = pendingUpdates;
    m_pendingRemovals = pendingRemovals;
    rebuildWorkingCopy();
    updateUnsavedState();
    MessageDialog::critical(this, tr("Save Changes"),
        tr("The schedule changes couldn't be saved:\n%1\n\nThey're still here: try again, or Discard them.")
            .arg(m_dutyController->lastError()));
    return false;
}

void ScheduleTab::discardChanges()
{
    if (!hasUnsavedChanges()) {
        return;
    }
    m_pendingAdds.clear();
    m_pendingUpdates.clear();
    m_pendingRemovals.clear();
    rebuildWorkingCopy();
    scheduleEdited();
}

void ScheduleTab::discardClicked()
{
    if (!hasUnsavedChanges()) {
        return;
    }
    const int count = int(m_pendingAdds.size() + m_pendingUpdates.size() + m_pendingRemovals.size());
    if (MessageDialog::question(this, tr("Discard Changes"),
            tr("Undo the %n schedule change(s) made since the last save?", nullptr, count)) != QMessageBox::Yes) {
        return;
    }
    discardChanges();
}

void ScheduleTab::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    // Another page was opened (minimizing the window doesn't count).
    if (!event->spontaneous()) {
        saveChanges();
    }
}
