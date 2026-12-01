#include "touchkeypanel.h"

#include "kbldocument.h"
#include "touchpage.h"
#include "ui/charpicker.h"
#include "ui/icons.h"
#include "ui/ui.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>

#include <tuple>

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
    l->setForegroundRole(QPalette::PlaceholderText);
    return l;
}

QPushButton *button(const char *name, const QString &text, QWidget *parent)
{
    auto *b = new QPushButton(text, parent);
    b->setObjectName(QLatin1String(name));
    return b;
}

// A small icon-only button (a Fluent icon, tinted with the palette); its name and tooltip say what it does.
QToolButton *glyph(const QString &name, const QString &icon, const QString &accessible, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setObjectName(name);
    b->setIcon(ui::icon(icon));
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    b->setAccessibleName(accessible);
    b->setToolTip(accessible);
    b->setAutoRaise(true);
    return b;
}

QLineEdit *field(const char *name, const QString &accessible, const QString &placeholder, QWidget *parent)
{
    auto *f = new QLineEdit(parent);
    f->setObjectName(QLatin1String(name));
    f->setAccessibleName(accessible);
    f->setPlaceholderText(placeholder);
    return f;
}

QComboBox *choice(const char *name, const QString &accessible, QWidget *parent)
{
    auto *c = new QComboBox(parent);
    c->setObjectName(QLatin1String(name));
    c->setAccessibleName(accessible);
    c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    c->setMinimumContentsLength(6);
    return c;
}

// Ids as the format allows them in rows and lists: no white space, no comma.
bool validId(const QString &s)
{
    static const QRegularExpression re(QStringLiteral("^[^\\s,]{1,64}$"));
    return re.match(s).hasMatch();
}

// A positive number in key or row units; empty while typing is fine (an empty width clears it).
QValidator *unitsValidator(QObject *parent)
{
    return new QRegularExpressionValidator(QRegularExpression(QStringLiteral("^$|^[0-9]{0,3}(\\.[0-9]{0,4})?$")), parent);
}

QString str(const QVariantMap &m, const char *key)
{
    return m.value(QLatin1String(key)).toString();
}

QStringList moved(QStringList list, int i, int d)
{
    if (i + d >= 0 && i + d < list.size())
        list.swapItemsAt(i, i + d);
    return list;
}

void collectFocusable(QLayout *layout, QList<QWidget *> &out)
{
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        if (QWidget *w = item->widget()) {
            if (w->focusPolicy() & Qt::TabFocus)
                out << w;
            if (w->layout())
                collectFocusable(w->layout(), out);
        } else if (item->layout()) {
            collectFocusable(item->layout(), out);
        }
    }
}

} // namespace

TouchKeyPanel::TouchKeyPanel(KblDocument *doc, TouchPage *page, QWidget *parent) : QWidget(parent), m_doc(doc), m_page(page)
{
    setObjectName(QStringLiteral("touchKeyPanel"));
    m_stack = new QStackedLayout(this);
    m_stack->setContentsMargins(0, 0, 0, 0);

    auto *empty = new QLabel(tr("Select a key to see and change it.\nArrow keys move between keys; Enter edits."), this);
    empty->setObjectName(QStringLiteral("touchKeyPanelEmpty"));
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    empty->setMargin(12);
    m_stack->addWidget(empty);

    auto *scroll = m_scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content = new QWidget(scroll);
    auto *v = new QVBoxLayout(m_content);
    v->setContentsMargins(12, 12, 12, 12);

    m_title = new QLabel(m_content);
    m_title->setObjectName(QStringLiteral("touchKeyTitle"));
    m_title->setFont(ui::font(ui::Title));
    m_title->setWordWrap(true);
    v->addWidget(m_title);
    m_note = caption(QString(), m_content);
    m_note->setObjectName(QStringLiteral("touchKeyNote"));
    v->addWidget(m_note);
    m_back = button("touchKeyBack", QString(), m_content);
    connect(m_back, &QPushButton::clicked, this, [this] {
        if (atPlace())
            m_page->openKey(m_page->placeId());
        else
            m_doc->navigate(QStringLiteral("/json-view") + str(m_key, "pointer"));
    });
    v->addWidget(m_back, 0, Qt::AlignLeft);

    // The place: which key stands there, and moving, adding and removing keys without a mouse.
    {
        m_placeBox = new QWidget(m_content);
        auto *p = new QVBoxLayout(m_placeBox);
        p->setContentsMargins(0, 0, 0, 0);
        m_placeHeading = heading(QString(), m_placeBox);
        p->addWidget(m_placeHeading);
        auto *label = new QLabel(tr("Key id at this place"), m_placeBox);
        p->addWidget(label);
        m_place = choice("touchPlaceKey", tr("Key id at this place"), m_placeBox);
        m_place->setEditable(true);
        m_place->setInsertPolicy(QComboBox::NoInsert);
        m_place->setCompleter(nullptr); // typing "e" places e, not a longer id that starts with it
        label->setBuddy(m_place);
        p->addWidget(m_place);
        const auto place = [this](const QString &id) {
            if (atPlace() && validId(id))
                m_doc->placeTouchKey(m_set, m_layer, m_row, m_index, id);
        };
        connect(m_place, &QComboBox::activated, this, [this, place](int i) { place(m_place->itemText(i)); });
        connect(m_place->lineEdit(), &QLineEdit::returnPressed, this, [this, place] { place(m_place->currentText()); });

        auto *grid = new QGridLayout;
        m_moveLeft = button("touchMoveLeft", tr("Move Left"), m_placeBox);
        m_moveRight = button("touchMoveRight", tr("Move Right"), m_placeBox);
        m_moveUp = button("touchMoveToRowAbove", tr("To Row Above"), m_placeBox);
        m_moveDown = button("touchMoveToRowBelow", tr("To Row Below"), m_placeBox);
        m_moveLeft->setIcon(ui::icon(QStringLiteral("chevron_left_16_regular")));
        m_moveRight->setIcon(ui::icon(QStringLiteral("chevron_right_16_regular")));
        m_moveUp->setIcon(ui::icon(QStringLiteral("arrow_up_16_regular")));
        m_moveDown->setIcon(ui::icon(QStringLiteral("arrow_down_16_regular")));
        m_moveLeft->setAccessibleName(tr("Move Left"));
        m_moveRight->setAccessibleName(tr("Move Right"));
        m_moveUp->setAccessibleName(tr("Move to the Row Above"));
        m_moveDown->setAccessibleName(tr("Move to the Row Below"));
        grid->addWidget(m_moveLeft, 0, 0);
        grid->addWidget(m_moveRight, 0, 1);
        grid->addWidget(m_moveUp, 1, 0);
        grid->addWidget(m_moveDown, 1, 1);
        p->addLayout(grid);
        connect(m_moveLeft, &QPushButton::clicked, this, [this] { moveKey(m_row, m_index - 1); });
        connect(m_moveRight, &QPushButton::clicked, this, [this] { moveKey(m_row, m_index + 1); });
        const auto toRow = [this](int r) {
            const QString rows = QStringLiteral("/touch/%1/layers/%2/rows/%3").arg(m_set).arg(m_layer).arg(r);
            moveKey(r, qMin(m_index, m_doc->countAt(rows)));
        };
        connect(m_moveUp, &QPushButton::clicked, this, [this, toRow] { toRow(m_row - 1); });
        connect(m_moveDown, &QPushButton::clicked, this, [this, toRow] { toRow(m_row + 1); });

        auto *addRow = new QHBoxLayout;
        m_newKey = field("touchNewKey", tr("Key id to add"), tr("Key id or character"), m_placeBox);
        addRow->addWidget(m_newKey, 1);
        m_add = button("touchAddKey", tr("Add After"), m_placeBox);
        addRow->addWidget(m_add);
        p->addLayout(addRow);
        connect(m_newKey, &QLineEdit::textChanged, this, [this](const QString &t) { m_add->setEnabled(validId(t)); });
        const auto addAfter = [this] {
            const QString id = m_newKey->text();
            if (!atPlace() || !validId(id))
                return;
            const int r = m_row, i = m_index + 1;
            m_doc->insertTouchKey(m_set, m_layer, r, i, id);
            m_newKey->clear();
            m_page->selectPlace(r, i);
        };
        connect(m_add, &QPushButton::clicked, this, addAfter);
        connect(m_newKey, &QLineEdit::returnPressed, this, addAfter);

        m_remove = button("touchRemoveKey", tr("Remove from Row"), m_placeBox);
        p->addWidget(m_remove, 0, Qt::AlignLeft);
        connect(m_remove, &QPushButton::clicked, this, [this] {
            const int r = m_row, i = m_index;
            m_doc->removeTouchKey(m_set, m_layer, r, i);
            const int left = m_doc->countAt(QStringLiteral("/touch/%1/layers/%2/rows/%3").arg(m_set).arg(m_layer).arg(r));
            m_page->selectPlace(r, qMin(i, left - 1));
        });
        v->addWidget(m_placeBox);
    }

    // The key: shared by every place that names its id.
    v->addWidget(heading(tr("What the key does"), m_content));
    {
        auto *form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        m_output = field("touchOutput", tr("Output"), QString(), m_content);
        QFont big = m_output->font();
        big.setPointSizeF(big.pointSizeF() * 1.2);
        m_output->setFont(big);
        connect(m_output, &QLineEdit::editingFinished, this, [this] { commitText(m_output, "output"); });
        auto *outputLabel = new QLabel(tr("Output"), m_content);
        outputLabel->setBuddy(m_output);
        form->addRow(CharPicker::labelCell(outputLabel, m_output, CharPicker::Text, m_content), m_output);

        m_deadKey = choice("touchDeadKey", tr("Dead key"), m_content);
        form->addRow(tr("Dead key"), m_deadKey);
        m_function = choice("touchFunction", tr("Special key kind"), m_content);
        m_function->addItem(tr("(none)"), QString());
        m_function->addItem(tr("Backspace"), QStringLiteral("backspace"));
        m_function->addItem(tr("Enter"), QStringLiteral("enter"));
        m_function->addItem(tr("Tab"), QStringLiteral("tab"));
        m_function->addItem(tr("Escape"), QStringLiteral("escape"));
        m_function->addItem(tr("Shift"), QStringLiteral("shift"));
        m_function->addItem(tr("Caps Lock"), QStringLiteral("capsLock"));
        m_function->addItem(tr("Space"), QStringLiteral("space"));
        m_function->addItem(tr("Next keyboard (globe)"), QStringLiteral("nextKeyboard"));
        form->addRow(tr("Special key"), m_function);
        m_layerSwitch = choice("touchLayerSwitch", tr("Layer the key switches to"), m_content);
        form->addRow(tr("Switches to layer"), m_layerSwitch);
        const std::pair<QComboBox *, const char *> combos[] = {
            {m_deadKey, "deadKey"}, {m_function, "function"}, {m_layerSwitch, "layerId"}};
        for (const auto &entry : combos) {
            QComboBox *combo = entry.first;
            const char *member = entry.second;
            connect(combo, &QComboBox::activated, this, [this, combo, member](int i) {
                m_doc->setTouchKeyValue(m_keyId, QLatin1String(member), combo->itemData(i).toString());
            });
        }

        m_hint = field("touchHint", tr("Hint"), tr("small label, e.g. the long-press default"), m_content);
        connect(m_hint, &QLineEdit::editingFinished, this, [this] { commitText(m_hint, "hint"); });
        form->addRow(tr("Hint"), m_hint);
        m_width = field("touchWidth", tr("Width in key units"), tr("1 key unit"), m_content);
        m_width->setValidator(unitsValidator(m_width));
        connect(m_width, &QLineEdit::editingFinished, this, &TouchKeyPanel::commitWidth);
        form->addRow(tr("Width"), m_width);
        v->addLayout(form);

        m_stretch = new QCheckBox(tr("Stretches to fill its row"), m_content);
        m_stretch->setObjectName(QStringLiteral("touchStretch"));
        connect(m_stretch, &QCheckBox::clicked, this, [this](bool on) { m_doc->setTouchKeyValue(m_keyId, QStringLiteral("stretch"), on); });
        v->addWidget(m_stretch);
        m_gap = new QCheckBox(tr("Gap (empty space)"), m_content);
        m_gap->setObjectName(QStringLiteral("touchGap"));
        connect(m_gap, &QCheckBox::clicked, this, [this](bool on) { m_doc->setTouchKeyValue(m_keyId, QStringLiteral("gap"), on); });
        v->addWidget(m_gap);
    }

    // Long press and multi-tap: ordered lists of key ids. A new entry that is a single character and names no key
    // defines a key that types it.
    m_longPress.member = QStringLiteral("longPressKeyIds");
    m_longPress.withDefault = true;
    buildList(m_longPress, tr("Long press"), tr("No long-press choices."), v);
    m_multiTap.member = QStringLiteral("multiTapKeyIds");
    buildList(m_multiTap, tr("Multi-tap"), tr("No multi-tap keys. The first entry is typed on the second quick tap."), v);

    // Flicks: paths of directions and the key each types.
    {
        m_flickBox = new QVBoxLayout;
        v->addLayout(m_flickBox);
        m_flickBox->addWidget(heading(tr("Flicks"), m_content));
        m_flicksEmpty = caption(tr("No flicks. A flick is a path of directions (n, ne, e, se, s, sw, w, nw) and the key it types."), m_content);
        m_flickBox->addWidget(m_flicksEmpty);
        m_flickRows = new QWidget(m_content);
        m_flickBox->addWidget(m_flickRows);
        new QVBoxLayout(m_flickRows);
        m_flickRows->layout()->setContentsMargins(0, 0, 0, 0);
        auto *add = new QHBoxLayout;
        m_flickDirections = field("touchFlickDirections", tr("Flick directions"), tr("ne"), m_content);
        m_flickDirections->setValidator(new QRegularExpressionValidator(
            QRegularExpression(QStringLiteral("^((n|e|s|w|ne|nw|se|sw)( |$))*$")), m_flickDirections));
        m_flickDirections->setMaximumWidth(80);
        add->addWidget(m_flickDirections);
        m_flickKey = field("touchFlickKey", tr("Key the flick types"), tr("key id"), m_content);
        add->addWidget(m_flickKey, 1);
        m_flickAdd = button("touchFlickAdd", tr("Add"), m_content);
        m_flickAdd->setAccessibleName(tr("Add flick"));
        add->addWidget(m_flickAdd);
        m_flickBox->addLayout(add);
        const auto syncAdd = [this] {
            m_flickAdd->setEnabled(!m_flickDirections->text().trimmed().isEmpty() && validId(m_flickKey->text()));
        };
        connect(m_flickDirections, &QLineEdit::textChanged, this, syncAdd);
        connect(m_flickKey, &QLineEdit::textChanged, this, syncAdd);
        connect(m_flickAdd, &QPushButton::clicked, this, &TouchKeyPanel::addFlick);
        connect(m_flickKey, &QLineEdit::returnPressed, this, &TouchKeyPanel::addFlick);
        syncAdd();
    }

    // The place's row: its height (the row tools above the keys add, move and remove rows).
    {
        m_rowBox = new QWidget(m_content);
        auto *r = new QVBoxLayout(m_rowBox);
        r->setContentsMargins(0, 0, 0, 0);
        m_rowHeading = heading(QString(), m_rowBox);
        r->addWidget(m_rowHeading);
        auto *form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        m_rowHeight = field("touchRowHeight", tr("Row height, relative to the other rows"), QString(), m_rowBox);
        m_rowHeight->setValidator(unitsValidator(m_rowHeight));
        connect(m_rowHeight, &QLineEdit::editingFinished, this, &TouchKeyPanel::commitRowHeight);
        form->addRow(tr("Height"), m_rowHeight);
        r->addLayout(form);
        v->addWidget(m_rowBox);
    }
    v->addStretch(1);

    scroll->setWidget(m_content);
    m_stack->addWidget(scroll);
    connect(page, &TouchPage::placeChanged, this, &TouchKeyPanel::refresh);
    refresh();
}

void TouchKeyPanel::buildList(List &list, const QString &title, const QString &empty, QVBoxLayout *into)
{
    list.box = new QVBoxLayout;
    into->addLayout(list.box);
    list.box->addWidget(heading(title, m_content));
    list.empty = caption(empty, m_content);
    list.box->addWidget(list.empty);
    list.rows = new QWidget(m_content);
    new QVBoxLayout(list.rows);
    list.rows->layout()->setContentsMargins(0, 0, 0, 0);
    list.box->addWidget(list.rows);
    if (list.withDefault) {
        list.noDefault = button("longPressNoDefault", tr("No Default Choice"), m_content);
        list.noDefault->setFlat(true);
        connect(list.noDefault, &QPushButton::clicked, this,
                [this] { m_doc->setTouchKeyValue(m_keyId, QStringLiteral("longPressDefaultKeyId"), QString()); });
        list.box->addWidget(list.noDefault, 0, Qt::AlignLeft);
    }
    auto *add = new QHBoxLayout;
    list.add = field("", tr("Add to %1").arg(title), tr("Key id or character"), m_content);
    list.add->setObjectName(list.member + QStringLiteral("Add"));
    add->addWidget(list.add, 1);
    list.addButton = button("", tr("Add"), m_content);
    list.addButton->setObjectName(list.member + QStringLiteral("AddButton"));
    list.addButton->setAccessibleName(tr("Add to %1").arg(title));
    list.addButton->setEnabled(false);
    add->addWidget(list.addButton);
    list.box->addLayout(add);
    connect(list.add, &QLineEdit::textChanged, this,
            [this, &list](const QString &t) { list.addButton->setEnabled(validId(t) && t != m_keyId); });
    connect(list.add, &QLineEdit::returnPressed, this, [this, &list] { addToList(list); });
    connect(list.addButton, &QPushButton::clicked, this, [this, &list] { addToList(list); });
}

QVBoxLayout *TouchKeyPanel::freshRows(QWidget *&rows, QVBoxLayout *into)
{
    // The old rows may hold the button whose click led here: hide them now, delete them later.
    const int at = into->indexOf(rows);
    rows->hide();
    into->removeWidget(rows);
    rows->setParent(nullptr); // out of the panel at once (no stale names or tab stops), deleted once the click is done
    rows->deleteLater();
    rows = new QWidget(m_content);
    auto *l = new QVBoxLayout(rows);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(2);
    into->insertWidget(at, rows);
    return l;
}

void TouchKeyPanel::refocus(QWidget *rows, const QString &name, QWidget *fallback)
{
    if (name.isEmpty())
        return;
    rows->show(); // a layout shows new children only later
    auto *w = rows->findChild<QWidget *>(name);
    if (w && w->isEnabled())
        w->setFocus(Qt::OtherFocusReason);
    else
        fallback->setFocus(Qt::OtherFocusReason);
}

void TouchKeyPanel::rebuildList(List &list, const QStringList &ids)
{
    QWidget *focused = QApplication::focusWidget();
    QString had = focused && list.rows->isAncestorOf(focused) ? focused->objectName() : QString();
    if (m_refocus.startsWith(list.member))
        had = m_refocus;
    list.ids = ids;
    QVBoxLayout *rowsLayout = freshRows(list.rows, list.box);
    const QString def = str(m_key, "longPressDefault");
    const int n = int(ids.size());
    for (int i = 0; i < n; ++i) {
        const QString id = ids[i];
        const auto name = [&list, i](const char *what) { return list.member + QLatin1String(what) + QString::number(i); };
        auto *row = new QWidget(list.rows);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(2);
        if (list.withDefault) {
            auto *radio = new QRadioButton(row);
            radio->setObjectName(name("Default"));
            radio->setAutoExclusive(false);
            radio->setChecked(def == id);
            radio->setAccessibleName(tr("Default choice %1").arg(id));
            radio->setToolTip(tr("The choice preselected when the popup opens"));
            // A click on the default choice would uncheck it; it stays the default.
            connect(radio, &QRadioButton::clicked, this, [this, id, radio] {
                m_doc->setTouchKeyValue(m_keyId, QStringLiteral("longPressDefaultKeyId"), id);
                radio->setChecked(str(m_key, "longPressDefault") == id);
            });
            h->addWidget(radio);
        }
        const QVariantMap k = m_doc->touchKey(id);
        const QString label = str(k, "label");
        auto *text = new QLabel(!label.isEmpty() && label != id ? id + QStringLiteral("  ") + label : id, row);
        QFont f = text->font();
        f.setPointSizeF(f.pointSizeF() * 1.1);
        text->setFont(f);
        text->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        h->addWidget(text, 1);
        auto *up = glyph(name("Up"), QStringLiteral("arrow_up_16_regular"), tr("Move %1 up").arg(id), row);
        up->setEnabled(i > 0);
        connect(up, &QToolButton::clicked, this, [this, &list, i] {
            m_refocus = list.member + (i - 1 > 0 ? QStringLiteral("Up%1") : QStringLiteral("Down%1")).arg(i - 1);
            m_doc->setTouchKeyList(m_keyId, list.member, moved(list.ids, i, -1));
        });
        auto *down = glyph(name("Down"), QStringLiteral("arrow_down_16_regular"), tr("Move %1 down").arg(id), row);
        down->setEnabled(i < n - 1);
        connect(down, &QToolButton::clicked, this, [this, &list, i, n] {
            m_refocus = list.member + (i + 1 < n - 1 ? QStringLiteral("Down%1") : QStringLiteral("Up%1")).arg(i + 1);
            m_doc->setTouchKeyList(m_keyId, list.member, moved(list.ids, i, 1));
        });
        auto *edit = glyph(name("Edit"), QStringLiteral("edit_16_regular"), tr("Edit key %1").arg(id), row);
        connect(edit, &QToolButton::clicked, this, [this, id] {
            m_page->openKey(id);
            focusFirst();
        });
        auto *remove = glyph(name("Remove"), QStringLiteral("dismiss_16_regular"), tr("Remove %1").arg(id), row);
        connect(remove, &QToolButton::clicked, this, [this, &list, i, n] {
            m_refocus = n > 1 ? list.member + QStringLiteral("Remove%1").arg(qMin(i, n - 2)) : list.member + QStringLiteral("Add");
            QStringList rest = list.ids;
            rest.removeAt(i);
            m_doc->setTouchKeyList(m_keyId, list.member, rest);
        });
        for (QToolButton *b : {up, down, edit, remove})
            h->addWidget(b);
        rowsLayout->addWidget(row);
    }
    list.empty->setVisible(ids.isEmpty());
    if (list.noDefault)
        list.noDefault->setVisible(!def.isEmpty());
    refocus(list.rows, had, list.add);
}

void TouchKeyPanel::rebuildFlicks()
{
    QWidget *focused = QApplication::focusWidget();
    QString had = focused && m_flickRows->isAncestorOf(focused) ? focused->objectName() : QString();
    if (m_refocus.startsWith(QLatin1String("touchFlick")))
        had = m_refocus;
    m_flicks = m_doc->flickSegments(m_keyId);
    QVBoxLayout *rowsLayout = freshRows(m_flickRows, m_flickBox);
    const int n = int(m_flicks.size());
    for (int i = 0; i < n; ++i) {
        const QVariantMap seg = m_flicks[i].toMap();
        auto *row = new QWidget(m_flickRows);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        auto *text = new QLabel(str(seg, "directions") + QStringLiteral("  →  ") + str(seg, "keyId"), row);
        text->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        h->addWidget(text, 1);
        auto *remove = glyph(QStringLiteral("touchFlickRemove%1").arg(i), QStringLiteral("dismiss_16_regular"),
                             tr("Remove the flick %1").arg(str(seg, "directions")), row);
        connect(remove, &QToolButton::clicked, this, [this, i, n] {
            m_refocus = n > 1 ? QStringLiteral("touchFlickRemove%1").arg(qMin(i, n - 2)) : QStringLiteral("touchFlickDirections");
            QVariantList rest = m_flicks;
            rest.removeAt(i);
            m_doc->setFlickSegments(m_keyId, rest);
        });
        h->addWidget(remove);
        rowsLayout->addWidget(row);
    }
    m_flicksEmpty->setVisible(m_flicks.isEmpty());
    refocus(m_flickRows, had, m_flickDirections);
}

void TouchKeyPanel::addToList(List &list)
{
    const QString id = list.add->text();
    if (m_keyId.isEmpty() || !validId(id) || id == m_keyId)
        return;
    list.add->clear();
    m_doc->setTouchKeyList(m_keyId, list.member, list.ids + QStringList{id});
}

void TouchKeyPanel::addFlick()
{
    const QString dirs = m_flickDirections->text().trimmed();
    const QString key = m_flickKey->text();
    if (m_keyId.isEmpty() || dirs.isEmpty() || !validId(key))
        return;
    QVariantList segs = m_flicks;
    segs << QVariantMap{{QStringLiteral("directions"), dirs}, {QStringLiteral("keyId"), key}};
    m_flickDirections->clear();
    m_flickKey->clear();
    m_doc->setFlickSegments(m_keyId, segs);
}

void TouchKeyPanel::moveKey(int toRow, int toIndex)
{
    if (atPlace() && m_doc->moveTouchKey(m_set, m_layer, m_row, m_index, toRow, toIndex))
        m_page->selectPlace(toRow, toIndex);
}

void TouchKeyPanel::commitText(QLineEdit *f, const char *member)
{
    f->setModified(false);
    if (!m_keyId.isEmpty() && f->text() != str(m_key, member))
        m_doc->setTouchKeyValue(m_keyId, QLatin1String(member), f->text());
}

void TouchKeyPanel::commitWidth()
{
    m_width->setModified(false);
    if (m_keyId.isEmpty())
        return;
    const bool has = m_key.value(QStringLiteral("hasWidth")).toBool();
    const double now = m_key.value(QStringLiteral("width")).toDouble();
    const QString text = m_width->text().trimmed();
    if (text.isEmpty()) {
        if (has)
            m_doc->setTouchKeyValue(m_keyId, QStringLiteral("width"), QString());
        return;
    }
    bool ok = false;
    const double w = text.toDouble(&ok);
    if (!ok || w < 0.01 || w > 100) {
        m_width->setText(has ? QString::number(now) : QString());
        return;
    }
    if (!has || w != now)
        m_doc->setTouchKeyValue(m_keyId, QStringLiteral("width"), w);
}

void TouchKeyPanel::commitRowHeight()
{
    m_rowHeight->setModified(false);
    if (!atPlace())
        return;
    const QVariant cur = m_doc->valueAt(QStringLiteral("/touch/%1/layers/%2/rowHeights/%3").arg(m_set).arg(m_layer).arg(m_row));
    const double now = cur.isValid() ? cur.toDouble() : 1;
    bool ok = false;
    const double h = m_rowHeight->text().trimmed().toDouble(&ok);
    if (!ok || h < 0.01 || h > 100) {
        m_rowHeight->setText(QString::number(now));
        return;
    }
    if (h != now)
        m_doc->setTouchRowHeight(m_set, m_layer, m_row, h);
}

void TouchKeyPanel::commitPending()
{
    if (m_keyId.isEmpty() || !m_doc->loaded())
        return;
    if (m_output->isModified())
        commitText(m_output, "output");
    if (m_hint->isModified())
        commitText(m_hint, "hint");
    if (m_width->isModified())
        commitWidth();
    if (m_rowHeight->isModified())
        commitRowHeight();
}

QSize TouchKeyPanel::minimumSizeHint() const
{
    QSize s = QWidget::minimumSizeHint();
    s.setWidth(qMax(s.width(), ui::scrollAreaMinimumWidth(m_scroll)));
    return s;
}

void TouchKeyPanel::focusFirst()
{
    if (m_placeBox->isVisibleTo(this))
        m_place->setFocus(Qt::TabFocusReason);
    else if (m_output->isEnabled()) {
        m_output->setFocus(Qt::TabFocusReason);
        m_output->selectAll();
    } else
        m_function->setFocus(Qt::TabFocusReason);
}

void TouchKeyPanel::refresh()
{
    const auto target = [this] {
        const QString opened = m_page->openedKey();
        return std::make_tuple(m_page->setIndex(), m_page->layerIndex(), m_page->selectedRow(), m_page->selectedIndex(),
                               opened.isEmpty() ? m_page->placeId() : opened);
    };
    const bool moved = target() != std::make_tuple(m_set, m_layer, m_row, m_index, m_keyId);
    if (moved) {
        commitPending(); // against the key shown so far; it may change the document and refresh first
        if (std::get<4>(target()) != m_keyId)
            for (QLineEdit *f : {m_newKey, m_longPress.add, m_multiTap.add, m_flickDirections, m_flickKey})
                f->clear();
    }
    std::tie(m_set, m_layer, m_row, m_index, m_keyId) = target();
    if (m_keyId.isEmpty() || !m_doc->loaded()) {
        m_key.clear();
        m_stack->setCurrentIndex(0);
        return;
    }
    m_stack->setCurrentIndex(1);
    m_key = m_doc->touchKey(m_keyId);
    const QString placeId = atPlace() ? m_page->placeId() : QString();

    m_title->setText(tr("Key %1").arg(m_keyId));
    const int uses = m_key.value(QStringLiteral("uses")).toInt();
    m_note->setText(!m_key.value(QStringLiteral("exists")).toBool()
                        ? tr("No key has this id. Give it an output below to define it.")
                    : m_key.value(QStringLiteral("implied")).toBool()
                        ? tr("Implied by its id (SPEC §8); the first change writes its definition.")
                    : uses > 1 ? tr("Used in %1 places: a change here changes all of them.").arg(uses)
                               : QString());
    m_note->setVisible(!m_note->text().isEmpty());
    m_back->setVisible(!atPlace() || placeId != m_keyId);
    m_back->setText(atPlace() ? tr("Back to the key at the selected place") : tr("Show in JSON"));

    m_placeBox->setVisible(atPlace());
    if (atPlace()) {
        const QString rows = QStringLiteral("/touch/%1/layers/%2/rows").arg(m_set).arg(m_layer);
        const int rowCount = m_doc->countAt(rows);
        const int rowLength = m_doc->countAt(rows + QStringLiteral("/%1").arg(m_row));
        m_placeHeading->setText(tr("At row %1, place %2").arg(m_row + 1).arg(m_index + 1));
        QLineEdit *edit = m_place->lineEdit();
        const bool typing = !moved && (m_place->hasFocus() || edit->hasFocus()) && edit->isModified();
        const QString typed = edit->text();
        {
            const QSignalBlocker block(m_place);
            m_place->clear();
            m_place->addItems(m_doc->touchKeyIds());
            m_place->setCurrentIndex(m_place->findText(placeId));
            m_place->setEditText(typing ? typed : placeId);
        }
        edit->setModified(typing);
        m_moveLeft->setEnabled(m_index > 0);
        m_moveRight->setEnabled(m_index < rowLength - 1);
        m_moveUp->setEnabled(m_row > 0);
        m_moveDown->setEnabled(m_row < rowCount - 1);
        m_add->setEnabled(validId(m_newKey->text()));
        m_remove->setEnabled(rowLength > 1);
    }

    const bool gap = m_key.value(QStringLiteral("gap")).toBool();
    const auto sync = [](QLineEdit *f, const QString &text) {
        if (!(f->hasFocus() && f->isModified()))
            f->setText(text);
    };
    sync(m_output, str(m_key, "output"));
    m_output->setEnabled(m_key.value(QStringLiteral("outputEditable")).toBool() && !gap);
    m_output->setPlaceholderText(str(m_key, "deadKey").isEmpty() ? tr("text it types") : tr("dead key %1").arg(str(m_key, "deadKey")));
    const auto fill = [](QComboBox *c, const QStringList &ids, const QString &current) {
        const QSignalBlocker block(c);
        c->clear();
        c->addItem(tr("(none)"), QString());
        for (const QString &id : ids)
            c->addItem(id, id);
        if (!current.isEmpty() && c->findData(current) < 0)
            c->addItem(current, current); // names something not there: shown, so that it can be changed
        c->setCurrentIndex(qMax(0, c->findData(current)));
    };
    fill(m_deadKey, m_doc->deadKeyIds(), str(m_key, "deadKey"));
    QStringList layerIds;
    for (const QVariant &l : m_doc->touchLayers(m_set))
        layerIds << l.toMap().value(QStringLiteral("id")).toString();
    fill(m_layerSwitch, layerIds, str(m_key, "layerId"));
    {
        const QSignalBlocker block(m_function);
        const QString fn = str(m_key, "function");
        if (!fn.isEmpty() && m_function->findData(fn) < 0)
            m_function->addItem(fn, fn);
        m_function->setCurrentIndex(qMax(0, m_function->findData(fn)));
    }
    for (QWidget *w : std::initializer_list<QWidget *>{m_deadKey, m_function, m_layerSwitch, m_hint, m_stretch})
        w->setEnabled(!gap);
    sync(m_hint, str(m_key, "hint"));
    sync(m_width, m_key.value(QStringLiteral("hasWidth")).toBool() ? QString::number(m_key.value(QStringLiteral("width")).toDouble()) : QString());
    {
        const QSignalBlocker s(m_stretch), g(m_gap);
        m_stretch->setChecked(m_key.value(QStringLiteral("stretch")).toBool());
        m_gap->setChecked(gap);
    }

    rebuildList(m_longPress, m_key.value(QStringLiteral("longPress")).toStringList());
    rebuildList(m_multiTap, m_key.value(QStringLiteral("multiTap")).toStringList());
    rebuildFlicks();
    m_refocus.clear();

    m_rowBox->setVisible(atPlace());
    if (atPlace()) {
        m_rowHeading->setText(tr("Row %1").arg(m_row + 1));
        const QVariant h = m_doc->valueAt(QStringLiteral("/touch/%1/layers/%2/rowHeights/%3").arg(m_set).arg(m_layer).arg(m_row));
        sync(m_rowHeight, QString::number(h.isValid() ? h.toDouble() : 1));
    }
    fixTabOrder();
}

// Rows of the lists are built again with every change, and a new widget goes to the end of the tab order: put the
// order back to the panel's reading order.
void TouchKeyPanel::fixTabOrder()
{
    QList<QWidget *> order;
    collectFocusable(m_content->layout(), order);
    for (int i = 1; i < order.size(); ++i)
        QWidget::setTabOrder(order[i - 1], order[i]);
}

} // namespace kbl
