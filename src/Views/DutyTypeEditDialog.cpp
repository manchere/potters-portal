#include "DutyTypeEditDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

#include "EmojiPicker.h"

DutyTypeEditDialog::DutyTypeEditDialog(const DutyType &dutyType, QWidget *parent)
    : FramelessDialog(parent)
    , m_id(dutyType.id())
{
    const QString title = dutyType.id() < 0 ? tr("Add Duty Type") : tr("Edit Duty Type");
    setWindowTitle(title);
    auto *heading = new QLabel(title, this);
    heading->setObjectName(QStringLiteral("pageTitle"));

    m_nameEdit = new QLineEdit(dutyType.name(), this);
    m_nameEdit->setPlaceholderText(tr("e.g. Ushering"));
    connect(m_nameEdit, &QLineEdit::textChanged, this, [this]() { m_nameError->clear(); });
    m_nameError = new QLabel(this);
    m_nameError->setObjectName(QStringLiteral("fieldError"));

    m_iconPicker = new EmojiPicker(EmojiPicker::Kind::DutyType, dutyType.icon(), this);
    m_iconPicker->setToolTip(tr("Suggested from the name -- pick another if it doesn't fit"));
    connect(m_nameEdit, &QLineEdit::textChanged, m_iconPicker, &EmojiPicker::suggestFor);
    m_iconPicker->suggestFor(dutyType.name());

    auto *form = new QFormLayout;
    form->addRow(tr("Name"), m_nameEdit);
    form->addRow(QString(), m_nameError);
    form->addRow(tr("Icon"), m_iconPicker);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &DutyTypeEditDialog::saveClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = contentLayout();
    layout->addWidget(heading);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

void DutyTypeEditDialog::saveClicked()
{
    if (m_nameEdit->text().trimmed().isEmpty()) {
        m_nameError->setText(tr("Name is required."));
        return;
    }
    accept();
}

DutyType DutyTypeEditDialog::dutyType() const
{
    return DutyType(m_id, m_nameEdit->text().trimmed(), m_iconPicker->icon());
}
