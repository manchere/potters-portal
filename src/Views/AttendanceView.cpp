#include "AttendanceView.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>

#include "ActionBar.h"
#include "Controllers/SundayRecordController.h"
#include "FramelessDialog.h"
#include "MessageDialog.h"

QString formatEuros(qint64 cents)
{
    if (cents < 0) {
        return QStringLiteral("—");
    }
    QString whole = QString::number(cents / 100);
    for (int i = int(whole.size()) - 3; i > 0; i -= 3) {
        whole.insert(i, QLatin1Char(','));
    }
    return QStringLiteral("€%1.%2").arg(whole).arg(cents % 100, 2, 10, QLatin1Char('0'));
}

qint64 parseEuros(const QString &text)
{
    QString cleaned = text;
    cleaned.remove(QRegularExpression(QStringLiteral("[€\\s\\x{00a0}\\x{202f}]")));
    if (cleaned.isEmpty()) {
        return -1;
    }
    // The last "." or "," followed by one or two digits is the decimal
    // point; any other separator groups thousands.
    static const QRegularExpression pattern(QStringLiteral("^([\\d.,]*?)(?:[.,](\\d{1,2}))?$"));
    const QRegularExpressionMatch match = pattern.match(cleaned);
    if (!match.hasMatch()) {
        return -2;
    }
    QString whole = match.captured(1);
    whole.remove(QLatin1Char('.')).remove(QLatin1Char(','));
    const QString fraction = match.captured(2).leftJustified(2, QLatin1Char('0'));
    if (whole.isEmpty() && match.captured(2).isEmpty()) {
        return -2;
    }
    bool ok = true;
    const qint64 euros = whole.isEmpty() ? 0 : whole.toLongLong(&ok);
    if (!ok) {
        return -2;
    }
    return euros * 100 + fraction.toInt();
}

namespace
{
    enum Column
    {
        ColumnDate,
        ColumnAttendance,
        ColumnOffering,
        ColumnNotes,
        ColumnBy,
        ColumnCount,
    };

    // A number cell that sorts as a number.
    QTableWidgetItem *numberItem(qint64 value, const QString &text)
    {
        auto *item = new QTableWidgetItem(text);
        item->setData(Qt::UserRole + 1, value);
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        return item;
    }

    QDate latestSunday()
    {
        const QDate today = QDate::currentDate();
        return today.addDays(-(today.dayOfWeek() % 7));
    }

    // Record or correct one Sunday: the headcount and the offering.
    class SundayRecordDialog : public FramelessDialog
    {
    public:
        // Translated with the page's strings.
        static QString tr(const char *text) { return QCoreApplication::translate("AttendanceView", text); }

        SundayRecordDialog(const QDate &date, const SundayRecord &record, bool pickDate, QWidget *parent)
            : FramelessDialog(parent)
        {
            const QString title = record.exists() ? tr("Edit Sunday") : tr("Record Sunday");
            setWindowTitle(title);
            auto *heading = new QLabel(title, this);
            heading->setObjectName(QStringLiteral("pageTitle"));

            // The last 26 Sundays, newest first, when it's a new record.
            m_dateCombo = new QComboBox(this);
            for (int i = 0; i < 26; ++i) {
                const QDate sunday = latestSunday().addDays(-7 * i);
                m_dateCombo->addItem(QLocale().toString(sunday, QStringLiteral("dddd d MMMM yyyy")), sunday);
            }
            const int index = m_dateCombo->findData(date);
            if (index >= 0) {
                m_dateCombo->setCurrentIndex(index);
            } else {
                m_dateCombo->insertItem(0, QLocale().toString(date, QStringLiteral("dddd d MMMM yyyy")), date);
                m_dateCombo->setCurrentIndex(0);
            }
            m_dateCombo->setEnabled(pickDate);

            m_attendance = new QSpinBox(this);
            m_attendance->setRange(0, 99999);
            m_attendance->setValue(record.attendance);
            m_attendance->setMinimumWidth(110);

            m_offering = new QLineEdit(record.hasOffering()
                    ? QString::number(record.offeringCents / 100.0, 'f', record.offeringCents % 100 ? 2 : 0)
                    : QString(), this);
            m_offering->setPlaceholderText(tr("e.g. 245.50 -- leave empty if not counted yet"));
            m_offeringError = new QLabel(this);
            m_offeringError->setObjectName(QStringLiteral("fieldError"));
            connect(m_offering, &QLineEdit::textChanged, this, [this] { m_offeringError->clear(); });

            m_notes = new QLineEdit(record.notes, this);
            m_notes->setPlaceholderText(tr("Optional, e.g. Baptism service"));

            auto *form = new QFormLayout;
            form->addRow(tr("Sunday"), m_dateCombo);
            form->addRow(tr("Attendance"), m_attendance);
            form->addRow(tr("Offering (€)"), m_offering);
            form->addRow(QString(), m_offeringError);
            form->addRow(tr("Notes"), m_notes);

            auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
            connect(buttons, &QDialogButtonBox::accepted, this, [this] {
                if (parseEuros(m_offering->text()) == -2) {
                    m_offeringError->setText(tr("Type an amount like 245.50."));
                    return;
                }
                accept();
            });
            connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

            auto *layout = contentLayout();
            layout->addWidget(heading);
            layout->addLayout(form);
            layout->addWidget(buttons);
        }

        SundayRecord record() const
        {
            SundayRecord record;
            record.serviceDate = m_dateCombo->currentData().toDate();
            record.attendance = m_attendance->value();
            record.offeringCents = std::max<qint64>(-1, parseEuros(m_offering->text()));
            record.notes = m_notes->text().trimmed();
            return record;
        }

    private:
        QComboBox *m_dateCombo = nullptr;
        QSpinBox *m_attendance = nullptr;
        QLineEdit *m_offering = nullptr;
        QLabel *m_offeringError = nullptr;
        QLineEdit *m_notes = nullptr;
    };
}

AttendanceView::AttendanceView(SundayRecordController *controller, QWidget *parent)
    : QWidget(parent)
    , m_controller(controller)
{
    auto *title = new QLabel(tr("Attendance"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(tr("How many came each Sunday and the offering collected, as the ushers "
                                   "counted them on the mobile app or entered them here."), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);

    m_periodCombo = new QComboBox(this);
    m_periodCombo->addItem(tr("Last 3 months"), 3);
    m_periodCombo->addItem(tr("Last 6 months"), 6);
    m_periodCombo->addItem(tr("Last 12 months"), 12);
    m_periodCombo->addItem(tr("This year"), 0);
    m_periodCombo->addItem(tr("Everything"), -1);
    m_periodCombo->setCurrentIndex(0);
    connect(m_periodCombo, &QComboBox::currentIndexChanged, this, &AttendanceView::refresh);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setObjectName(QStringLiteral("accentLabel"));
    m_summaryLabel->setWordWrap(true);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(ColumnCount);
    m_table->setHorizontalHeaderLabels({tr("Sunday"), tr("Attendance"), tr("Offering"), tr("Notes"), tr("Recorded by")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(ColumnNotes, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setAlternatingRowColors(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &AttendanceView::updateButtons);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this] { editClicked(); });

    m_recordButton = new QPushButton(tr("+  Record Sunday"), this);
    connect(m_recordButton, &QPushButton::clicked, this, &AttendanceView::recordClicked);
    m_editButton = new QPushButton(tr("Edit"), this);
    m_editButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_editButton, &QPushButton::clicked, this, &AttendanceView::editClicked);
    m_exportButton = new QPushButton(tr("Export CSV..."), this);
    m_exportButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_exportButton, &QPushButton::clicked, this, &AttendanceView::exportClicked);
    m_deleteButton = new QPushButton(tr("Delete"), this);
    m_deleteButton->setObjectName(QStringLiteral("dangerButton"));
    connect(m_deleteButton, &QPushButton::clicked, this, &AttendanceView::deleteClicked);

    auto *actionBar = new ActionBar(this);
    actionBar->addWidget(m_recordButton);
    actionBar->addWidget(m_editButton);
    actionBar->addSeparator();
    actionBar->addWidget(m_exportButton);
    actionBar->addStretch();
    actionBar->addWidget(m_deleteButton);

    auto *periodRow = new QHBoxLayout;
    periodRow->addWidget(new QLabel(tr("Show"), this));
    periodRow->addWidget(m_periodCombo);
    periodRow->addSpacing(12);
    periodRow->addWidget(m_summaryLabel, 1);

    auto *tableBox = new QGroupBox(tr("Sundays"), this);
    auto *tableLayout = new QVBoxLayout(tableBox);
    tableLayout->addWidget(m_table);
    m_totalLabel = new QLabel(tableBox);
    m_totalLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_totalLabel->setStyleSheet(QStringLiteral("font-size: 13pt; font-weight: 700; padding: 6px 4px 2px 4px;"));
    tableLayout->addWidget(m_totalLabel);

    auto *content = new QVBoxLayout;
    content->setSpacing(12);
    content->addWidget(title);
    content->addWidget(subtitle);
    content->addSpacing(6);
    content->addLayout(periodRow);
    content->addWidget(tableBox, 1);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(16);
    layout->addLayout(content, 1);
    layout->addWidget(actionBar);

    updateButtons();
}

void AttendanceView::setAccess(const User &user, const SectionAccess &access)
{
    m_user = user;
    m_access = access;
    updateButtons();
    if (isVisible() || m_records.isEmpty()) {
        refresh();
    }
}

void AttendanceView::refresh()
{
    const QDate today = QDate::currentDate();
    const int months = m_periodCombo->currentData().toInt();
    const QDate from = months > 0 ? today.addMonths(-months)
        : months == 0 ? QDate(today.year(), 1, 1)
                      : QDate(2000, 1, 1);
    const QDate keep = selectedDate();
    m_records = m_controller->recordsBetween(from, today);

    m_table->setSortingEnabled(false);
    m_table->setRowCount(int(m_records.size()));
    qint64 people = 0;
    qint64 offering = 0;
    int withOffering = 0;
    for (int row = 0; row < m_records.size(); ++row) {
        const SundayRecord &record = m_records[row];
        auto *dateItem = new QTableWidgetItem(QLocale().toString(record.serviceDate, QStringLiteral("ddd d MMM yyyy")));
        dateItem->setData(Qt::UserRole, record.serviceDate);
        m_table->setItem(row, ColumnDate, dateItem);
        auto *attendanceItem = numberItem(record.attendance, QString::number(record.attendance));
        QFont bold = attendanceItem->font();
        bold.setBold(true);
        attendanceItem->setFont(bold);
        m_table->setItem(row, ColumnAttendance, attendanceItem);
        m_table->setItem(row, ColumnOffering, numberItem(record.offeringCents, formatEuros(record.offeringCents)));
        m_table->setItem(row, ColumnNotes, new QTableWidgetItem(record.notes));
        m_table->setItem(row, ColumnBy, new QTableWidgetItem(record.recordedByName));
        people += record.attendance;
        if (record.hasOffering()) {
            offering += record.offeringCents;
            ++withOffering;
        }
        if (record.serviceDate == keep) {
            m_table->selectRow(row);
        }
    }

    m_totalLabel->setText(tr("Total offering: %1").arg(formatEuros(offering)));
    m_totalLabel->setToolTip(withOffering < m_records.size()
            ? tr("%n Sunday(s) in this period have no offering entered yet.", nullptr, int(m_records.size()) - withOffering)
            : QString());
    if (m_records.isEmpty()) {
        m_summaryLabel->setText(tr("No Sundays recorded in this period yet."));
    } else {
        const int count = int(m_records.size());
        QString summary = tr("%n Sunday(s) · average attendance %1 · total offering %2", nullptr, count)
                              .arg(qRound(double(people) / count))
                              .arg(formatEuros(offering));
        if (withOffering > 0) {
            summary += tr(" · average offering %1").arg(formatEuros(offering / withOffering));
        }
        m_summaryLabel->setText(summary);
    }
    updateButtons();
}

QDate AttendanceView::selectedDate() const
{
    const int row = m_table->currentRow();
    const QTableWidgetItem *item = row >= 0 && m_table->selectionModel()->hasSelection() ? m_table->item(row, ColumnDate) : nullptr;
    return item ? item->data(Qt::UserRole).toDate() : QDate();
}

void AttendanceView::updateButtons()
{
    const bool selected = selectedDate().isValid();
    m_recordButton->setVisible(m_access.create);
    m_editButton->setVisible(m_access.update);
    m_editButton->setEnabled(selected);
    m_deleteButton->setVisible(m_access.remove);
    m_deleteButton->setEnabled(selected);
    m_exportButton->setEnabled(!m_records.isEmpty());
}

void AttendanceView::recordClicked()
{
    // The latest Sunday not recorded yet, else the latest one.
    QDate date = latestSunday();
    for (int i = 0; i < 26; ++i) {
        const QDate sunday = latestSunday().addDays(-7 * i);
        if (std::none_of(m_records.cbegin(), m_records.cend(),
                         [&sunday](const SundayRecord &r) { return r.serviceDate == sunday; })) {
            date = sunday;
            break;
        }
    }
    editSunday(date);
}

void AttendanceView::editClicked()
{
    const QDate date = selectedDate();
    if (date.isValid() && m_access.update) {
        editSunday(date);
    }
}

void AttendanceView::editSunday(const QDate &date)
{
    const SundayRecord existing = m_controller->recordFor(date);
    if (existing.exists() ? !m_access.update : !m_access.create) {
        return;
    }
    SundayRecordDialog dialog(date, existing, !existing.exists(), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const SundayRecord record = dialog.record();
    // Picking a Sunday that already has a record replaces it, so ask (and
    // only someone who may change records can).
    const bool replaces = !existing.exists() && record.serviceDate != date
        && m_controller->recordFor(record.serviceDate).exists();
    if (replaces && !m_access.update) {
        MessageDialog::critical(this, tr("Record Sunday"),
            tr("%1 is already recorded, and you can't change recorded Sundays.")
                .arg(QLocale().toString(record.serviceDate, QStringLiteral("d MMMM yyyy"))));
        return;
    }
    if (replaces
        && MessageDialog::question(this, tr("Record Sunday"),
               tr("%1 is already recorded. Replace it?")
                   .arg(QLocale().toString(record.serviceDate, QStringLiteral("d MMMM yyyy"))))
            != QMessageBox::Yes) {
        return;
    }
    if (!m_controller->save(record, m_user.id())) {
        MessageDialog::critical(this, tr("Record Sunday"), m_controller->lastError());
        return;
    }
    refresh();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (m_table->item(row, ColumnDate)->data(Qt::UserRole).toDate() == record.serviceDate) {
            m_table->selectRow(row);
        }
    }
}

void AttendanceView::deleteClicked()
{
    const QDate date = selectedDate();
    if (!date.isValid() || !m_access.remove) {
        return;
    }
    if (MessageDialog::question(this, tr("Delete Record"),
            tr("Delete the attendance and offering recorded for %1?")
                .arg(QLocale().toString(date, QStringLiteral("d MMMM yyyy"))))
        != QMessageBox::Yes) {
        return;
    }
    if (!m_controller->remove(date)) {
        MessageDialog::critical(this, tr("Delete Record"), m_controller->lastError());
        return;
    }
    refresh();
}

void AttendanceView::exportClicked()
{
    const QString defaultPath = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
        + QStringLiteral("/attendance.csv");
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Attendance"), defaultPath,
                                                      tr("Spreadsheet (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        MessageDialog::critical(this, tr("Export Attendance"), file.errorString());
        return;
    }
    const auto field = [](const QString &text) {
        QString quoted = text;
        quoted.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QStringLiteral("\"%1\"").arg(quoted);
    };
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << "Date,Attendance,Offering (EUR),Notes,Recorded by\n";
    for (const SundayRecord &record : std::as_const(m_records)) {
        out << record.serviceDate.toString(Qt::ISODate) << ',' << record.attendance << ','
            << (record.hasOffering() ? QString::number(record.offeringCents / 100.0, 'f', 2) : QString()) << ','
            << field(record.notes) << ',' << field(record.recordedByName) << '\n';
    }
}
