#include "EmojiPicker.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

#include "FramelessDialog.h"

namespace
{
    QStringList words(const char *list)
    {
        return QString::fromUtf8(list).split(QLatin1Char('|'), Qt::SkipEmptyParts);
    }

    // Emoji contain no letters or digits; a long sequence (e.g. a family
    // emoji with skin tones) is still well under 32 UTF-16 units.
    bool looksLikeEmoji(const QString &text)
    {
        if (text.isEmpty() || text.size() > 32) {
            return false;
        }
        for (const QChar c : text) {
            if (c.isLetterOrNumber() || c.isSpace()) {
                return false;
            }
        }
        return true;
    }

    // FramelessDialog keeps contentLayout() for subclasses.
    class CustomIconDialog : public FramelessDialog
    {
    public:
        using FramelessDialog::FramelessDialog;
        using FramelessDialog::contentLayout;
    };
}

EmojiPicker::EmojiPicker(Kind kind, const QString &icon, QWidget *parent)
    : QComboBox(parent)
    , m_kind(kind)
    , m_choices(choicesFor(kind))
{
    setMaxVisibleItems(14);
    for (const Choice &choice : std::as_const(m_choices)) {
        addItem(choice.emoji + QStringLiteral("   ") + choice.label, choice.emoji);
    }

    const QString initial = icon.trimmed().isEmpty() ? defaultIcon(kind) : icon.trimmed();
    if (findData(initial) < 0) {
        // An icon from before this list existed (or typed in by hand):
        // keep it as the first choice so saving doesn't silently change it.
        insertItem(0, initial + QStringLiteral("   ") + tr("Current icon"), initial);
    }
    addItem(QStringLiteral("✏️   ") + tr("Other..."));
    setItemData(count() - 1, true, OtherRole);
    setItemData(count() - 1, tr("Use any emoji that isn't in this list"), Qt::ToolTipRole);

    selectIcon(initial);
    m_lastIconIndex = currentIndex();
    m_autoSuggest = initial == defaultIcon(kind);

    // activated() fires only for the user's own choice, not for
    // setCurrentIndex() from suggestFor().
    connect(this, &QComboBox::activated, this, &EmojiPicker::activatedAt);
    connect(this, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0 && !itemData(index, OtherRole).toBool()) {
            m_lastIconIndex = index;
        }
    });
}

void EmojiPicker::activatedAt(int index)
{
    if (!itemData(index, OtherRole).toBool()) {
        m_autoSuggest = false;
        return;
    }
    const QString custom = askForCustomIcon();
    if (custom.isEmpty()) {
        setCurrentIndex(m_lastIconIndex);
        return;
    }
    m_autoSuggest = false;
    if (findData(custom) < 0) {
        insertItem(0, custom + QStringLiteral("   ") + tr("Custom icon"), custom);
    }
    selectIcon(custom);
}

QString EmojiPicker::askForCustomIcon()
{
    CustomIconDialog dialog(this);
    dialog.setWindowTitle(tr("Other icon"));
    auto *heading = new QLabel(tr("Other icon"), &dialog);
    heading->setObjectName(QStringLiteral("pageTitle"));
    auto *hint = new QLabel(tr("Type or paste a single emoji. On Windows, press Win + . to open the emoji panel."),
                            &dialog);
    hint->setObjectName(QStringLiteral("mutedLabel"));
    hint->setWordWrap(true);
    auto *edit = new QLineEdit(&dialog);
    edit->setPlaceholderText(QStringLiteral("🙂"));
    edit->setMaxLength(32);
    auto *error = new QLabel(&dialog);
    error->setObjectName(QStringLiteral("fieldError"));
    connect(edit, &QLineEdit::textChanged, error, &QLabel::clear);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&dialog, edit, error]() {
        if (!looksLikeEmoji(edit->text().trimmed())) {
            error->setText(tr("That doesn't look like an emoji -- use an emoji, not letters or numbers."));
            return;
        }
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto *layout = dialog.contentLayout();
    layout->addWidget(heading);
    layout->addWidget(hint);
    layout->addWidget(edit);
    layout->addWidget(error);
    layout->addWidget(buttons);
    edit->setFocus();

    return dialog.exec() == QDialog::Accepted ? edit->text().trimmed() : QString();
}

QString EmojiPicker::icon() const
{
    const QString icon = currentData().toString();
    return icon.isEmpty() ? defaultIcon(m_kind) : icon;
}

QString EmojiPicker::defaultIcon(Kind kind)
{
    return kind == Kind::Team ? QStringLiteral("\U0001F465")  // 👥
                              : QStringLiteral("\U0001F4CB"); // 📋
}

void EmojiPicker::suggestFor(const QString &name)
{
    if (!m_autoSuggest) {
        return;
    }
    const QString lowered = name.trimmed().toLower();
    if (!lowered.isEmpty()) {
        for (const Choice &choice : std::as_const(m_choices)) {
            for (const QString &keyword : choice.keywords) {
                if (lowered.contains(keyword)) {
                    selectIcon(choice.emoji);
                    return;
                }
            }
        }
    }
    selectIcon(defaultIcon(m_kind));
}

void EmojiPicker::selectIcon(const QString &icon)
{
    const int index = findData(icon);
    if (index >= 0) {
        setCurrentIndex(index);
    }
}

QVector<EmojiPicker::Choice> EmojiPicker::choicesFor(Kind kind)
{
    // Order matters for suggestFor(): the first entry with a matching
    // keyword wins, so more specific keywords come before general ones.
    if (kind == Kind::Team) {
        return {
            {QStringLiteral("\U0001F465"), tr("Team (general)"), {}},
            {QStringLiteral("\U0001F6CE️"), tr("Ushers"), words("usher|huissier|placeur|protocol")},
            {QStringLiteral("\U0001F39A️"), tr("Sound desk"), words("sound|audio|mixer|mixing|sono|régie")},
            {QStringLiteral("\U0001F3A5"), tr("Media / Video"), words("media|média|video|vidéo|camera|caméra|stream|live")},
            {QStringLiteral("\U0001F5A5️"), tr("Projection / Slides"), words("projection|projector|slide|screen|écran|computer|lyrics")},
            {QStringLiteral("\U0001F4A1"), tr("Lighting"), words("light|lumière|éclairage")},
            {QStringLiteral("\U0001F4F8"), tr("Photography"), words("photo")},
            {QStringLiteral("\U0001F3A4"), tr("Choir / Worship"), words("choir|chorale|chœur|worship|louange|praise|sing|chant")},
            {QStringLiteral("\U0001F3B8"), tr("Band / Musicians"), words("band|music|musique|musicien|orchestr|groupe")},
            {QStringLiteral("\U0001F64F"), tr("Prayer"), words("prayer|prière|intercession|intercesseur")},
            {QStringLiteral("\U0001F4D6"), tr("Teaching / Bible study"), words("teach|enseign|bible|study|étude|preach|prédic")},
            {QStringLiteral("\U0001F476"), tr("Children"), words("child|kid|enfant|nursery|sunday school|école du dimanche")},
            {QStringLiteral("\U0001F9D1‍\U0001F393"), tr("Youth"), words("youth|jeune|teen")},
            {QStringLiteral("\U0001F91D"), tr("Welcome / Greeters"), words("welcome|greet|accueil|bienvenue")},
            {QStringLiteral("☕"), tr("Hospitality / Refreshments"), words("hospitality|hospitalité|coffee|café|refresh|rafraîch")},
            {QStringLiteral("\U0001F9D1‍\U0001F373"), tr("Kitchen / Catering"), words("kitchen|cuisine|catering|traiteur|food|repas")},
            {QStringLiteral("\U0001F310"), tr("Translation"), words("transl|tradu|interpr")},
            {QStringLiteral("\U0001F6E1️"), tr("Security"), words("security|sécurité|safety")},
            {QStringLiteral("\U0001F697"), tr("Parking / Transport"), words("parking|transport|driver|chauffeur")},
            {QStringLiteral("\U0001FA7A"), tr("First aid"), words("first aid|secour|medical|médical|santé|health")},
            {QStringLiteral("\U0001F9F9"), tr("Cleaning"), words("clean|nettoy|ménage|entretien")},
            {QStringLiteral("\U0001F3A8"), tr("Decoration"), words("decor|décor|flower|fleur")},
            {QStringLiteral("\U0001F4B0"), tr("Finance / Offering"), words("financ|offering|offrande|treasur|trésor|money")},
            {QStringLiteral("\U0001F4E2"), tr("Communication"), words("communic|announce|annonce|social")},
            {QStringLiteral("\U0001F6E0️"), tr("Technical / Maintenance"), words("tech|maintenance|repair|répar")},
        };
    }
    return {
        {QStringLiteral("\U0001F4CB"), tr("Duty (general)"), {}},
        {QStringLiteral("\U0001F3A4"), tr("Singing"), words("sing|chant|worship|louange|choir|chorale")},
        {QStringLiteral("\U0001F310"), tr("Translating"), words("transl|tradu|interpr")},
        {QStringLiteral("\U0001F4D6"), tr("Preaching"), words("preach|prédic|sermon|message|teach|enseign")},
        {QStringLiteral("\U0001F4DC"), tr("Scripture reading"), words("reading|lecture|scripture|bible")},
        {QStringLiteral("\U0001F64F"), tr("Prayer"), words("pray|prière|intercession")},
        {QStringLiteral("\U0001F4B0"), tr("Offering"), words("offer|offrande|tithe|dîme|collect|quête")},
        {QStringLiteral("\U0001F4E2"), tr("Announcement"), words("announce|annonce")},
        {QStringLiteral("\U0001F399️"), tr("MC / Host"), words("mc|host|présent|animat|moderat|modérat")},
        {QStringLiteral("\U0001F6CE️"), tr("Ushering"), words("usher|huissier|placeur|protocol")},
        {QStringLiteral("\U0001F91D"), tr("Welcome"), words("welcome|greet|accueil|bienvenue")},
        {QStringLiteral("\U0001F39A️"), tr("Sound desk"), words("sound|audio|mixer|sono|régie")},
        {QStringLiteral("\U0001F3A5"), tr("Camera / Live stream"), words("camera|caméra|video|vidéo|stream|live|media|média")},
        {QStringLiteral("\U0001F5A5️"), tr("Slides / Projection"), words("slide|projection|screen|écran|lyrics|computer")},
        {QStringLiteral("\U0001F4A1"), tr("Lighting"), words("light|lumière|éclairage")},
        {QStringLiteral("\U0001F4F8"), tr("Photos"), words("photo")},
        {QStringLiteral("\U0001F3B9"), tr("Keyboard / Piano"), words("keyboard|piano|clavier|keys|organ|orgue")},
        {QStringLiteral("\U0001F3B8"), tr("Guitar / Bass"), words("guitar|guitare|bass|basse")},
        {QStringLiteral("\U0001F941"), tr("Drums"), words("drum|batterie|percussion")},
        {QStringLiteral("\U0001F35E"), tr("Communion"), words("communion|sainte cène|cène|lord's supper")},
        {QStringLiteral("\U0001F476"), tr("Children's church"), words("child|kid|enfant|nursery|sunday school|école du dimanche")},
        {QStringLiteral("☕"), tr("Refreshments"), words("refresh|rafraîch|coffee|café|hospitality|hospitalité")},
        {QStringLiteral("\U0001F9F9"), tr("Cleaning"), words("clean|nettoy|ménage")},
        {QStringLiteral("\U0001F697"), tr("Parking"), words("parking|transport|driver")},
        {QStringLiteral("\U0001F6E1️"), tr("Security"), words("security|sécurité|safety")},
        {QStringLiteral("\U0001FA7A"), tr("First aid"), words("first aid|secour|medical|médical")},
    };
}
