#include "keypanel.h"

#include "kbldocument.h"
#include "ui/charpicker.h"
#include "ui/ui.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QStyle>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace kbl {

namespace {

QLabel *heading(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setFont(ui::font(ui::Subtitle));
    l->setContentsMargins(0, 8, 0, 0);
    return l;
}

QLabel *caption(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    return l;
}

QString str(const QVariantMap &m, const char *key)
{
    return m.value(QLatin1String(key)).toString();
}

} // namespace

KeyPanel::KeyPanel(KblDocument *doc, QWidget *parent) : QWidget(parent), m_doc(doc)
{
    setObjectName(QStringLiteral("keyPanel"));
    m_stack = new QStackedLayout(this);
    m_stack->setContentsMargins(0, 0, 0, 0);

    auto *empty = new QLabel(tr("Select a key to see and change what it types.\nArrow keys move between keys; Enter edits."), this);
    empty->setObjectName(QStringLiteral("keyPanelEmpty"));
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    empty->setMargin(12);
    m_stack->addWidget(empty);

    auto *scroll = m_scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setFocusPolicy(Qt::NoFocus); // Tab goes to the fields; the area scrolls to the focused one
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget(scroll);
    auto *v = new QVBoxLayout(content);
    v->setContentsMargins(12, 12, 12, 12);

    m_title = new QLabel(content);
    m_title->setObjectName(QStringLiteral("keyTitle"));
    m_title->setFont(ui::font(ui::Title));
    v->addWidget(m_title);
    m_notDeclared = caption(tr("Not declared in positions; it has no scan code."), content);
    v->addWidget(m_notDeclared);

    // A modifier key is held to choose a layer; a binding on it is an error (SPEC §19, general.bindingOnModifier).
    m_modifierNote = caption(tr("A modifier key: hold it to choose a layer (each layer names the modifiers it serves). "
                                "A modifier key types nothing, so it has no binding."), content);
    m_modifierNote->setObjectName(QStringLiteral("modifierNote"));
    v->addWidget(m_modifierNote);

    m_layerHeading = heading(QString(), content);
    v->addWidget(m_layerHeading);
    auto *kindLabel = new QLabel(tr("Binding"), content);
    m_kindLabel = kindLabel;
    v->addWidget(kindLabel);
    m_kind = new QComboBox(content);
    m_kind->setObjectName(QStringLiteral("bindingKind"));
    m_kind->setAccessibleName(tr("Binding kind"));
    m_kind->addItem(tr("Types text"), QStringLiteral("text"));
    m_kind->addItem(tr("Dead key"), QStringLiteral("deadKey"));
    m_kind->addItem(tr("Key from the keys list"), QStringLiteral("key"));
    m_kind->addItem(tr("Explicitly nothing"), QStringLiteral("nothing"));
    m_kind->addItem(tr("No binding (falls back)"), QStringLiteral("unbound"));
    kindLabel->setBuddy(m_kind);
    v->addWidget(m_kind);
    connect(m_kind, &QComboBox::activated, this, &KeyPanel::kindActivated);

    m_jsonNote = caption(QString(), content);
    v->addWidget(m_jsonNote);
    m_showJson = new QPushButton(tr("Show in JSON"), content);
    m_showJson->setObjectName(QStringLiteral("showBindingJson"));
    connect(m_showJson, &QPushButton::clicked, this,
            [this] { m_doc->navigate(QStringLiteral("/json-view") + str(m_binding, "pointer")); });
    v->addWidget(m_showJson, 0, Qt::AlignLeft);

    m_textLabel = new QLabel(tr("Text"), content);
    m_text = new QLineEdit(content);
    m_text->setObjectName(QStringLiteral("bindingText"));
    m_text->setAccessibleName(tr("Text the key types"));
    QFont big = m_text->font();
    big.setPointSizeF(big.pointSizeF() * 1.3);
    m_text->setFont(big);
    m_textLabel->setBuddy(m_text);
    v->addLayout(CharPicker::row(m_textLabel, m_text, CharPicker::Text, content));
    v->addWidget(m_text);
    connect(m_text, &QLineEdit::editingFinished, this, &KeyPanel::commitText);
    connect(m_text, &QLineEdit::textEdited, this, [this](const QString &t) {
        m_cp->setText(codePoints(t));
        setCodePointsBad(false);
    });

    m_cpLabel = new QLabel(tr("Code points"), content);
    m_cp = new QLineEdit(content);
    m_cp->setObjectName(QStringLiteral("bindingCodePoints"));
    m_cp->setAccessibleName(tr("Code points of the text"));
    m_cp->setPlaceholderText(tr("e.g. U+0060"));
    m_cp->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_cpLabel->setBuddy(m_cp);
    m_cpWarning = new QAction(style()->standardIcon(QStyle::SP_MessageBoxWarning),
                              tr("Write code points as U+XXXX, separated by spaces"), m_cp);
    v->addLayout(CharPicker::row(m_cpLabel, m_cp, CharPicker::CodePoints, content));
    v->addWidget(m_cp);
    connect(m_cp, &QLineEdit::textEdited, this, [this](const QString &t) {
        QString ignored;
        setCodePointsBad(!fromCodePoints(t, &ignored));
    });
    connect(m_cp, &QLineEdit::editingFinished, this, &KeyPanel::commitCodePoints);

    m_refLabel = new QLabel(content);
    v->addWidget(m_refLabel);
    m_ref = new QComboBox(content);
    m_ref->setObjectName(QStringLiteral("bindingRef"));
    m_ref->setAccessibleName(tr("Referenced id"));
    m_refLabel->setBuddy(m_ref);
    v->addWidget(m_ref);
    connect(m_ref, &QComboBox::activated, this, [this](int i) { commitRef(m_ref->itemText(i)); });
    m_refNote = caption(QString(), content);
    v->addWidget(m_refNote);
    m_openDeadKey = new QPushButton(content);
    m_openDeadKey->setObjectName(QStringLiteral("openDeadKey"));
    connect(m_openDeadKey, &QPushButton::clicked, this,
            [this] { m_doc->navigate(QStringLiteral("/deadKeys/") + str(m_binding, "value")); });
    v->addWidget(m_openDeadKey, 0, Qt::AlignLeft);

    v->addWidget(heading(tr("Position"), content));
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_scan = new QLineEdit(content);
    m_scan->setObjectName(QStringLiteral("scanCode"));
    m_scan->setAccessibleName(tr("Scan code"));
    m_scan->setPlaceholderText(tr("e.g. 1E or E01D"));
    m_scan->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_scan->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("^$|^([0-9A-Fa-f]{2}|[Ee][01][0-9A-Fa-f]{2})$")), m_scan));
    connect(m_scan, &QLineEdit::editingFinished, this, &KeyPanel::commitScanCode);
    form->addRow(tr("Scan code"), m_scan);
    m_name = new QLineEdit(content);
    m_name->setObjectName(QStringLiteral("positionName"));
    m_name->setAccessibleName(tr("Windows key name"));
    m_name->setPlaceholderText(tr("shown by Windows' key-name lists"));
    connect(m_name, &QLineEdit::editingFinished, this, &KeyPanel::commitName);
    m_nameLabel = new QLabel(tr("Windows name"), content);
    m_nameLabel->setBuddy(m_name);
    form->addRow(m_nameLabel, m_name);
    m_numLock = new QCheckBox(tr("Number-pad key (Num Lock)"), content);
    m_numLock->setObjectName(QStringLiteral("numLock"));
    connect(m_numLock, &QCheckBox::clicked, this, [this](bool on) {
        const QString p = str(m_pos, "pointer") + QStringLiteral("/numLock");
        if (on)
            m_doc->setValueAt(p, true, tr("Num Lock on %1").arg(m_position));
        else
            m_doc->removeAt(p, tr("No Num Lock on %1").arg(m_position));
    });
    form->addRow(QString(), m_numLock);
    // positions.<p>.finger.
    m_finger = new QComboBox(content);
    m_finger->setObjectName(QStringLiteral("finger"));
    m_finger->setAccessibleName(tr("Finger"));
    m_finger->addItem(tr("Not set"), QString());
    const std::pair<const char *, const char *> fingers[] = {
        {"LP", QT_TR_NOOP("left pinky")},  {"LR", QT_TR_NOOP("left ring")},   {"LM", QT_TR_NOOP("left middle")},
        {"LI", QT_TR_NOOP("left index")},  {"LT", QT_TR_NOOP("left thumb")},  {"RT", QT_TR_NOOP("right thumb")},
        {"RI", QT_TR_NOOP("right index")}, {"RM", QT_TR_NOOP("right middle")}, {"RR", QT_TR_NOOP("right ring")},
        {"RP", QT_TR_NOOP("right pinky")}};
    for (const auto &[value, label] : fingers)
        m_finger->addItem(QStringLiteral("%1 — %2").arg(QLatin1String(value), tr(label)), QLatin1String(value));
    connect(m_finger, &QComboBox::activated, this, [this](int i) {
        const QString value = m_finger->itemData(i).toString();
        if (m_position.isEmpty() || value == str(m_pos, "finger"))
            return;
        const QString p = str(m_pos, "pointer") + QStringLiteral("/finger");
        if (value.isEmpty())
            m_doc->removeAt(p, tr("Clear finger of %1").arg(m_position));
        else
            m_doc->setValueAt(p, value, tr("Set finger of %1").arg(m_position));
    });
    m_fingerLabel = new QLabel(tr("Finger"), content);
    m_fingerLabel->setBuddy(m_finger);
    form->addRow(m_fingerLabel, m_finger);
    v->addLayout(form);

    v->addWidget(heading(tr("All layers"), content));
    m_all = new QTreeWidget(content);
    m_all->setObjectName(QStringLiteral("allLayers"));
    m_all->setAccessibleName(tr("All layers"));
    m_all->setColumnCount(2);
    m_all->setHeaderHidden(true);
    m_all->setRootIsDecorated(false);
    m_all->setUniformRowHeights(true);
    m_all->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_all->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_all->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_all->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_all->header()->setStretchLastSection(false);
    connect(m_all, &QTreeWidget::itemActivated, this,
            [this](QTreeWidgetItem *item) { emit selectLayer(item->data(0, Qt::UserRole).toInt()); });
    connect(m_all, &QTreeWidget::itemClicked, this,
            [this](QTreeWidgetItem *item) { emit selectLayer(item->data(0, Qt::UserRole).toInt()); });
    v->addWidget(m_all);
    v->addStretch(1);

    scroll->setWidget(content);
    m_stack->addWidget(scroll);
    refresh();
}

QSize KeyPanel::minimumSizeHint() const
{
    QSize s = QWidget::minimumSizeHint();
    s.setWidth(qMax(s.width(), ui::scrollAreaMinimumWidth(m_scroll)));
    return s;
}

bool KeyPanel::fromCodePoints(const QString &codes, QString *text)
{
    static const QRegularExpression sep(QStringLiteral("[\\s,]+"));
    static const QRegularExpression one(QStringLiteral("^(?:[Uu]\\+|0[xX])?([0-9A-Fa-f]{1,6})$"));
    QString out;
    for (const QString &part : codes.trimmed().split(sep, Qt::SkipEmptyParts)) {
        const auto m = one.match(part);
        if (!m.hasMatch())
            return false;
        const uint v = m.captured(1).toUInt(nullptr, 16);
        if (v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
            return false;
        const char32_t c = v;
        out += QString::fromUcs4(&c, 1);
    }
    *text = out;
    return true;
}

void KeyPanel::setTarget(int layer, const QString &position)
{
    if (layer == m_layer && position == m_position)
        return;
    commitPending();
    m_layer = layer;
    m_position = position;
    refresh();
}

void KeyPanel::commitPending()
{
    if (m_position.isEmpty())
        return;
    if (m_text->isModified())
        commitText();
    else if (m_cp->isModified())
        commitCodePoints();
    if (m_scan->isModified())
        commitScanCode();
    if (m_name->isModified())
        commitName();
}

QString KeyPanel::currentText() const
{
    const QString kind = str(m_binding, "kind");
    return kind == QLatin1String("text") || kind == QLatin1String("action") ? str(m_binding, "value") : QString();
}

QString KeyPanel::kindChoice() const
{
    const QString k = m_binding.value(QStringLiteral("kind"), QStringLiteral("unbound")).toString();
    return k == QLatin1String("action") ? QStringLiteral("text") : k;
}

void KeyPanel::refresh()
{
    if (m_position.isEmpty() || !m_doc->loaded()) {
        m_binding.clear();
        m_pos.clear();
        m_stack->setCurrentIndex(0);
        return;
    }
    m_stack->setCurrentIndex(1);
    m_binding = m_doc->bindingAt(m_layer, m_position);
    m_pos = m_doc->positionInfo(m_position);
    const QVariantMap layerInfo = m_doc->layers().value(m_layer).toMap();

    m_title->setText(m_position);
    m_notDeclared->setVisible(!m_pos.value(QStringLiteral("exists")).toBool());
    m_layerHeading->setText(tr("In layer %1").arg(str(layerInfo, "label")));
    m_modifierOnly = m_pos.value(QStringLiteral("modifier")).toBool();
    for (const QVariant &v : m_doc->bindingsForPosition(m_position))
        if (str(v.toMap(), "kind") != QLatin1String("unbound"))
            m_modifierOnly = false; // a binding there (an error validate reports) stays editable, to remove it

    const QString kind = m_binding.value(QStringLiteral("kind"), QStringLiteral("unbound")).toString();
    static const QStringList editable{QStringLiteral("text"), QStringLiteral("deadKey"), QStringLiteral("key"),
                                      QStringLiteral("nothing"), QStringLiteral("unbound"), QStringLiteral("action")};
    {
        const QSignalBlocker b(m_kind);
        m_kind->setEnabled(editable.contains(kind));
        m_kind->setCurrentIndex(qMax(0, m_kind->findData(kindChoice())));
    }
    m_jsonNote->setText(tr("This binding (%1) is edited in the JSON page.").arg(kind));

    {
        const QSignalBlocker b(m_text);
        m_text->setText(currentText());
        const QString fallback = str(m_binding, "fallback");
        m_text->setPlaceholderText(fallback.isEmpty() ? tr("Type the character(s)")
                                                      : tr("Caps Lock fallback: %1").arg(fallback));
    }
    m_cp->setText(codePoints(m_text->text()));
    setCodePointsBad(false);

    {
        const QSignalBlocker b(m_scan), n(m_name), l(m_numLock), f(m_finger);
        m_scan->setText(str(m_pos, "scanCode"));
        m_name->setText(str(m_pos, "name"));
        const bool windows = m_pos.value(QStringLiteral("windows")).toBool();
        m_name->setVisible(windows);
        m_nameLabel->setVisible(windows);
        m_numLock->setChecked(m_pos.value(QStringLiteral("numLock")).toBool());
        const QString finger = str(m_pos, "finger");
        m_finger->setCurrentIndex(qMax(0, m_finger->findData(finger)));
    }

    m_all->clear();
    for (const QVariant &v : m_doc->bindingsForPosition(m_position)) {
        const QVariantMap m = v.toMap();
        const QString k = str(m, "kind");
        const QString fallback = str(m, "fallback");
        const QString shown = k == QLatin1String("unbound") ? (fallback.isEmpty() ? QStringLiteral("—") : fallback)
                                                            : str(m, "display");
        auto *item = new QTreeWidgetItem(m_all, {str(m, "layerLabel"), shown});
        const int layer = m.value(QStringLiteral("layer")).toInt();
        item->setData(0, Qt::UserRole, layer);
        QFont f = item->font(1);
        f.setPointSizeF(f.pointSizeF() * 1.15);
        f.setItalic(k == QLatin1String("unbound") && !fallback.isEmpty());
        item->setFont(1, f);
        if (k == QLatin1String("unbound"))
            item->setForeground(1, palette().brush(QPalette::PlaceholderText));
        else if (k == QLatin1String("deadKey"))
            item->setForeground(1, palette().brush(QPalette::Link));
        if (layer == m_layer)
            m_all->setCurrentItem(item);
    }
    const int rows = m_all->topLevelItemCount();
    const int rowHeight = rows ? m_all->sizeHintForRow(0) : 0;
    m_all->setFixedHeight(rows * rowHeight + 2 * m_all->frameWidth() + 2);

    syncVisibility();
}

void KeyPanel::syncVisibility()
{
    const QString choice = m_kind->currentData().toString();
    m_modifierNote->setVisible(m_pos.value(QStringLiteral("modifier")).toBool());
    m_layerHeading->setVisible(!m_modifierOnly);
    m_kindLabel->setVisible(!m_modifierOnly);
    m_kind->setVisible(!m_modifierOnly);
    const bool on = m_kind->isEnabled() && !m_modifierOnly;
    const bool json = !m_kind->isEnabled() && !m_modifierOnly;
    m_jsonNote->setVisible(json);
    m_showJson->setVisible(json);
    const bool text = on && (choice == QLatin1String("text") || choice == QLatin1String("unbound"));
    m_textLabel->setVisible(text);
    m_text->setVisible(text);
    m_cpLabel->setVisible(text);
    m_cp->setVisible(text);

    const bool dead = choice == QLatin1String("deadKey");
    const bool ref = on && (dead || choice == QLatin1String("key"));
    m_refLabel->setVisible(ref);
    m_ref->setVisible(ref);
    if (ref) {
        const QSignalBlocker b(m_ref);
        m_refLabel->setText(dead ? tr("Dead key") : tr("Key"));
        m_ref->setEditable(!dead);
        m_ref->clear();
        m_ref->addItems(dead ? m_doc->deadKeyIds() : m_doc->keyIds());
        const QString value = str(m_binding, "kind") == choice ? str(m_binding, "value") : QString();
        m_ref->setCurrentIndex(m_ref->findText(value));
        if (!dead) {
            m_ref->setCompleter(nullptr); // typing "e" refers to e, not to a longer id that starts with it
            m_ref->setInsertPolicy(QComboBox::NoInsert);
            m_ref->setEditText(value);
            connect(m_ref->lineEdit(), &QLineEdit::returnPressed, this, [this] { commitRef(m_ref->currentText()); },
                    Qt::UniqueConnection);
        }
    }
    m_refNote->setVisible(ref && m_ref->count() == 0);
    m_refNote->setText(dead ? tr("The layout has no dead keys yet; add one on the Dead Keys page.")
                            : tr("The layout has no keys list; type an id (a single letter or digit is an implied key)."));
    const bool openDead = on && dead && str(m_binding, "kind") == QLatin1String("deadKey");
    m_openDeadKey->setVisible(openDead);
    m_openDeadKey->setText(tr("Open Dead Key “%1”").arg(str(m_binding, "value")));
}

void KeyPanel::kindActivated()
{
    const QString v = m_kind->currentData().toString();
    if (v == QLatin1String("unbound") || v == QLatin1String("nothing")) {
        m_doc->setBinding(m_layer, m_position, v, QString());
    } else if (v == QLatin1String("deadKey") && !m_doc->deadKeyIds().isEmpty()) {
        m_doc->setBinding(m_layer, m_position, v, m_doc->deadKeyIds().constFirst());
    } else if (v == QLatin1String("key") && !m_doc->keyIds().isEmpty()) {
        m_doc->setBinding(m_layer, m_position, v, m_doc->keyIds().constFirst());
    } else {
        syncVisibility();
        if (v == QLatin1String("text"))
            m_text->setFocus(Qt::OtherFocusReason);
    }
}

void KeyPanel::focusBinding()
{
    if (m_text->isVisible()) {
        m_text->setFocus(Qt::OtherFocusReason);
        m_text->selectAll();
    } else {
        m_kind->setFocus(Qt::OtherFocusReason);
    }
}

void KeyPanel::commitText()
{
    m_text->setModified(false);
    if (m_position.isEmpty() || m_text->text() == currentText())
        return;
    m_doc->setBinding(m_layer, m_position, QStringLiteral("text"), m_text->text());
}

void KeyPanel::commitCodePoints()
{
    m_cp->setModified(false);
    QString t;
    if (!fromCodePoints(m_cp->text(), &t)) {
        setCodePointsBad(true);
        return;
    }
    setCodePointsBad(false);
    if (!m_position.isEmpty() && t != currentText())
        m_doc->setBinding(m_layer, m_position, QStringLiteral("text"), t);
}

void KeyPanel::commitScanCode()
{
    m_scan->setModified(false);
    const QString text = m_scan->text();
    if (m_position.isEmpty() || text == str(m_pos, "scanCode"))
        return;
    const QString p = str(m_pos, "pointer") + QStringLiteral("/scanCode");
    if (text.isEmpty())
        m_doc->removeAt(p, tr("Clear scan code of %1").arg(m_position));
    else
        m_doc->setValueAt(p, text, tr("Set scan code of %1").arg(m_position));
}

void KeyPanel::commitName()
{
    m_name->setModified(false);
    const QString text = m_name->text();
    if (m_position.isEmpty() || text == str(m_pos, "name"))
        return;
    // targets.windows.keys.<position>.name; clearing the last member of the entry removes the entry, and the last
    // entry `keys` (the Windows output stays added).
    const QString p = str(m_pos, "namePointer");
    if (text.isEmpty()) {
        QStringList t = m_doc->splitPointer(p);
        t.removeLast();
        QString remove = p;
        if (m_doc->keysAt(m_doc->pointerFor(t)) == QStringList{QStringLiteral("name")}) {
            remove = m_doc->pointerFor(t);
            t.removeLast();
            if (m_doc->countAt(m_doc->pointerFor(t)) == 1)
                remove = m_doc->pointerFor(t);
        }
        m_doc->removeAt(remove, tr("Clear name of %1").arg(m_position));
    } else {
        m_doc->setValueAt(p, text, tr("Rename %1").arg(m_position));
    }
}

void KeyPanel::commitRef(const QString &id)
{
    if (m_position.isEmpty() || id.isEmpty())
        return;
    const QString kind = m_kind->currentData().toString();
    if (str(m_binding, "kind") == kind && str(m_binding, "value") == id)
        return;
    m_doc->setBinding(m_layer, m_position, kind, id);
}

void KeyPanel::setCodePointsBad(bool bad)
{
    const bool shown = m_cp->actions().contains(m_cpWarning);
    if (bad && !shown)
        m_cp->addAction(m_cpWarning, QLineEdit::TrailingPosition);
    else if (!bad && shown)
        m_cp->removeAction(m_cpWarning);
    m_cp->setToolTip(bad ? m_cpWarning->text() : QString());
    m_cp->setProperty("invalid", bad);
}

} // namespace kbl
