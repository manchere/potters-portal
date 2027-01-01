#pragma once

#include <QVector>
#include <QWidget>

#include "Models/AccessRights.h"
#include "Models/SundayRecord.h"
#include "Models/User.h"

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;
class SundayRecordController;

// "Attendance" page: each Sunday's headcount and offering, as the ushers
// entered them from the mobile app or here.
// A period picker, totals and averages for it, and CSV export.
//
// Who sees it and who may record, change or delete a Sunday is the
// Attendance section of the access rights.
class AttendanceView : public QWidget
{
    Q_OBJECT

public:
    explicit AttendanceView(SundayRecordController *controller, QWidget *parent = nullptr);

    void setAccess(const User &user, const SectionAccess &access);

public slots:
    void refresh();

private slots:
    void recordClicked();
    void editClicked();
    void deleteClicked();
    void exportClicked();

private:
    // Opens the dialog for date (filled from what's saved) and saves.
    void editSunday(const QDate &date);
    QDate selectedDate() const;
    void updateButtons();

    SundayRecordController *m_controller = nullptr;
    User m_user;
    SectionAccess m_access;
    QVector<SundayRecord> m_records;

    QComboBox *m_periodCombo = nullptr;
    QLabel *m_summaryLabel = nullptr;
    // Under the table: the period's total offering.
    QLabel *m_totalLabel = nullptr;
    QTableWidget *m_table = nullptr;
    QPushButton *m_recordButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_exportButton = nullptr;
};

// Euro cents as "€1,250.50" ("—" for none), and back from what was typed
// ("1250", "1 250,50", "€12.5"): -1 for empty, -2 for unreadable.
QString formatEuros(qint64 cents);
qint64 parseEuros(const QString &text);
