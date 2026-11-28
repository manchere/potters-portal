#include "MemberSundayDialog.h"

#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "Controllers/DutyTypeController.h"
#include "Controllers/UserController.h"
#include "Badge.h"
#include "MemberBadge.h"
#include "Models/DutyType.h"

namespace
{
// Every Sunday button is this same square, whatever it says.
constexpr int kSundaySize = 76;
constexpr int kSundayGap = 8;
// How far the strip reaches either side of the shown Sunday, in weeks.
constexpr int kWeeksBack = 8;
constexpr int kWeeksAhead = 26;

// The same colors as the mobile app's Time off strip (sundayColors in
// mobile/src/theme).
QString stateColor(MemberSundayDialog::DayState state)
{
    switch (state) {
    case MemberSundayDialog::DayState::Away:
        return QStringLiteral("#c0392b");
    case MemberSundayDialog::DayState::Pending:
        return QStringLiteral("#dd6b20");
    case MemberSundayDialog::DayState::OnDuty:
        return QStringLiteral("#1f8a4c");
    case MemberSundayDialog::DayState::Free:
        break;
    }
    return QString();
}

QString stateLabel(MemberSundayDialog::DayState state)
{
    switch (state) {
    case MemberSundayDialog::DayState::Away:
        return MemberSundayDialog::tr("Away");
    case MemberSundayDialog::DayState::Pending:
        return MemberSundayDialog::tr("Pending");
    case MemberSundayDialog::DayState::OnDuty:
        return MemberSundayDialog::tr("On duty");
    case MemberSundayDialog::DayState::Free:
        break;
    }
    return MemberSundayDialog::tr("Free");
}
} // namespace

MemberSundayDialog::MemberSundayDialog(
    const User &member,
    const Team &team,
    const QDate &sunday,
    const QVector<Duty> &sundayDuties,
    bool markedAway,
    const QHash<QDate, DayState> &memberSundays,
    bool canEdit,
    UserController *userController,
    DutyTypeController *dutyTypeController,
    QWidget *parent)
    : FramelessDialog(parent)
{
    setWindowTitle(member.name());

    // --- Who ------------------------------------------------------------------
    auto *nameLabel = new QLabel(member.name(), this);
    nameLabel->setObjectName(QStringLiteral("pageTitle"));
    auto *detailsLabel = new QLabel(this);
    detailsLabel->setObjectName(QStringLiteral("mutedLabel"));
    QStringList details;
    if (!member.phone().isEmpty()) {
        details << member.phone();
    }
    detailsLabel->setText(details.join(QStringLiteral("  ·  ")));
    detailsLabel->setVisible(!details.isEmpty());
    auto *dateLabel = new QLabel(QLocale().toString(sunday, QStringLiteral("dddd d MMMM yyyy")), this);
    dateLabel->setObjectName(QStringLiteral("pageSubtitle"));

    auto *whoText = new QVBoxLayout;
    whoText->setSpacing(2);
    if (team.id() >= 0) {
        // Their team as a badge beside their name, so it can't be mistaken
        // for one of the duties listed below.
        auto *nameRow = new QHBoxLayout;
        nameRow->setSpacing(10);
        nameRow->addWidget(nameLabel);
        auto *teamBadge = Badge::team(team.icon(), team.name(), this);
        teamBadge->setToolTip(tr("Team"));
        nameRow->addWidget(teamBadge, 0, Qt::AlignVCenter);
        nameRow->addStretch(1);
        whoText->addLayout(nameRow);
    } else {
        whoText->addWidget(nameLabel);
    }
    whoText->addWidget(detailsLabel);
    whoText->addWidget(dateLabel);
    auto *whoRow = new QHBoxLayout;
    whoRow->setSpacing(14);
    whoRow->addWidget(MemberBadge::make(member.name(), member.color(), 56, this), 0, Qt::AlignTop);
    whoRow->addLayout(whoText, 1);

    auto *layout = contentLayout();
    layout->addLayout(whoRow);
    layout->addWidget(buildSundayStrip(sunday, memberSundays));

    if (markedAway) {
        auto *away = new QLabel(tr("Marked themselves away this Sunday."), this);
        away->setObjectName(QStringLiteral("accentLabel"));
        away->setWordWrap(true);
        layout->addWidget(away);
    }

    // --- Their part this Sunday --------------------------------------------------
    auto memberName = [userController](int id) {
        return id > 0 ? userController->userById(id).name() : QString();
    };
    auto addLine = [this](QVBoxLayout *box, const QString &title, const QString &detail) {
        auto *titleLabel = new QLabel(title, this);
        titleLabel->setStyleSheet(QStringLiteral("font-weight: 600;"));
        titleLabel->setWordWrap(true);
        box->addWidget(titleLabel);
        if (!detail.isEmpty()) {
            auto *detailLabel = new QLabel(detail, this);
            detailLabel->setObjectName(QStringLiteral("mutedLabel"));
            detailLabel->setWordWrap(true);
            box->addWidget(detailLabel);
        }
    };

    auto *servingBox = new QGroupBox(tr("Serving"), this);
    auto *servingLayout = new QVBoxLayout(servingBox);
    auto *backingBox = new QGroupBox(tr("Backing up"), this);
    auto *backingLayout = new QVBoxLayout(backingBox);
    int serving = 0;
    int backing = 0;
    for (const Duty &duty : sundayDuties) {
        const QString dutyName = dutyTypeController->dutyTypeById(duty.dutyTypeId()).iconAndName();
        if (duty.memberId() == member.id()) {
            QStringList detail;
            const QString backup = memberName(duty.supportMemberId());
            detail << (backup.isEmpty() ? tr("No backup") : tr("Backup: %1").arg(backup));
            if (!duty.notes().isEmpty()) {
                detail << duty.notes();
            }
            addLine(servingLayout, dutyName, detail.join(QStringLiteral("  ·  ")));
            ++serving;
        } else if (duty.supportMemberId() == member.id()) {
            const QString main = memberName(duty.memberId());
            addLine(backingLayout, dutyName,
                    main.isEmpty() ? tr("Nobody assigned yet") : tr("Covering for %1").arg(main));
            ++backing;
        }
    }
    if (serving == 0) {
        auto *none = new QLabel(tr("No duties this Sunday."), this);
        none->setObjectName(QStringLiteral("mutedLabel"));
        servingLayout->addWidget(none);
    }
    layout->addWidget(servingBox);
    if (backing > 0) {
        layout->addWidget(backingBox);
    } else {
        // Not in any layout, so it would sit at the dialog's top-left
        // corner; deleteLater() wouldn't run until the dialog closes (exec()
        // runs its own event loop), so delete it now.
        delete backingBox;
    }

    // --- Buttons -------------------------------------------------------------------
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *allDutiesButton = buttons->addButton(tr("All Duties..."), QDialogButtonBox::ActionRole);
    allDutiesButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(allDutiesButton, &QPushButton::clicked, this, [this]() {
        m_allDutiesRequested = true;
        accept();
    });
    if (canEdit) {
        QPushButton *editButton = buttons->addButton(tr("Edit on Schedule"), QDialogButtonBox::ActionRole);
        connect(editButton, &QPushButton::clicked, this, [this]() {
            m_editRequested = true;
            accept();
        });
    }
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    setMinimumWidth(520);
}

QWidget *MemberSundayDialog::buildSundayStrip(const QDate &shown, const QHash<QDate, DayState> &memberSundays)
{
    auto *row = new QWidget;
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(kSundayGap);

    QToolButton *shownButton = nullptr;
    const QDate last = shown.addDays(7 * kWeeksAhead);
    for (QDate date = shown.addDays(-7 * kWeeksBack); date <= last; date = date.addDays(7)) {
        const DayState state = memberSundays.value(date, DayState::Free);
        const QString color = stateColor(state);
        const bool isShown = date == shown;

        auto *button = new QToolButton(row);
        button->setFixedSize(kSundaySize, kSundaySize);
        button->setCursor(Qt::PointingHandCursor);
        button->setText(QStringLiteral("%1\n%2\n%3")
                            .arg(QLocale().toString(date, QStringLiteral("MMM")).toUpper())
                            .arg(date.day())
                            .arg(stateLabel(state)));
        button->setToolTip(QLocale().toString(date, QStringLiteral("dddd d MMMM yyyy")));
        // The shown Sunday gets a thick outline in the theme's highlight.
        const QString border = isShown
            ? QStringLiteral("3px solid palette(highlight)")
            : QStringLiteral("1px solid %1").arg(color.isEmpty() ? QStringLiteral("palette(mid)") : color);
        button->setStyleSheet(
            QStringLiteral("QToolButton { background: %1; color: %2; border: %3; border-radius: 10px; font-weight: 600; }"
                           "QToolButton:hover { border: %4; }")
                .arg(color.isEmpty() ? QStringLiteral("transparent") : color,
                     color.isEmpty() ? QStringLiteral("palette(text)") : QStringLiteral("#ffffff"),
                     border,
                     isShown ? border : QStringLiteral("2px solid palette(highlight)")));
        if (isShown) {
            shownButton = button;
        } else {
            connect(button, &QToolButton::clicked, this, [this, date]() {
                m_sundayRequested = date;
                accept();
            });
        }
        rowLayout->addWidget(button);
    }

    m_strip = new QScrollArea(this);
    m_strip->setWidget(row);
    m_strip->setFrameShape(QFrame::NoFrame);
    m_strip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_strip->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_strip->setFixedHeight(kSundaySize + m_strip->horizontalScrollBar()->sizeHint().height() + 6);
    m_strip->viewport()->installEventFilter(this);
    // Once laid out, bring the shown Sunday into view, with two before it
    // still visible on the left.
    QTimer::singleShot(0, this, [this, shownButton]() {
        if (shownButton) {
            m_strip->horizontalScrollBar()->setValue(qMax(0, shownButton->x() - 2 * (kSundaySize + kSundayGap)));
        }
    });
    return m_strip;
}

bool MemberSundayDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (m_strip && watched == m_strip->viewport() && event->type() == QEvent::Wheel) {
        const QPoint delta = static_cast<QWheelEvent *>(event)->angleDelta();
        const int steps = qAbs(delta.x()) > qAbs(delta.y()) ? delta.x() : delta.y();
        QScrollBar *bar = m_strip->horizontalScrollBar();
        bar->setValue(bar->value() - steps * (kSundaySize + kSundayGap) / 120);
        return true;
    }
    return FramelessDialog::eventFilter(watched, event);
}
