#include "deadkeyspage.h"

#include "kbldocument.h"
#include "ui/charpicker.h"
#include "ui/ui.h"

#include <QAction>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QToolButton>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace kbl {

namespace {
enum Column { BaseColumn, ResultColumn, NoteColumn };
}

DeadKeysPage::DeadKeysPage(KblDocument *doc, QWidget *parent) : Page(parent), m_doc(doc)
{
    auto *outer = new QHBoxLayout(this);
    auto *split = new QSplitter(Qt::Horizontal, this);
    split->setChildrenCollapsible(false);
    outer->addWidget(split);

    // Left: the dead keys and adding one.
    auto *left = new QWidget(split);
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    auto *listLabel = new QLabel(tr("&Dead keys"), left);
    listLabel->setFont(ui::font(ui::Subtitle));
    lv->addWidget(listLabel);
    m_list = new QListWidget(left);
    m_list->setObjectName(QStringLiteral("deadKeyList"));
    m_list->setAccessibleName(tr("Dead keys"));
    listLabel->setBuddy(m_list);
    lv->addWidget(m_list, 1);
    m_empty = new QLabel(tr("No dead keys. A dead key waits for the next key and combines with it."), left);
    m_empty->setWordWrap(true);
    m_empty->setForegroundRole(QPalette::PlaceholderText);
    lv->addWidget(m_empty);
    auto *addRow = new QHBoxLayout;
    m_newId = new QLineEdit(left);
    m_newId->setObjectName(QStringLiteral("newDeadKeyId"));
    m_newId->setPlaceholderText(tr("new id, e.g. acute"));
    m_newId->setAccessibleName(tr("New dead key id"));
    m_newSpacing = new QLineEdit(left);
    m_newSpacing->setObjectName(QStringLiteral("newDeadKeySpacing"));
    m_newSpacing->setPlaceholderText(QStringLiteral("´"));
    m_newSpacing->setMaximumWidth(m_newSpacing->fontMetrics().horizontalAdvance(QLatin1Char('M')) * 4);
    m_newSpacing->setAlignment(Qt::AlignHCenter);
    m_newSpacing->setAccessibleName(tr("The character the new dead key stands for"));
    m_newSpacing->setToolTip(tr("The character the dead key stands for"));
    m_addKey = new QPushButton(tr("Add"), left);
    m_addKey->setObjectName(QStringLiteral("addDeadKey"));
    m_addKey->setAccessibleName(tr("Add dead key"));
    lv->addWidget(m_newId);
    addRow->addWidget(m_newSpacing);
    addRow->addStretch(1);
    addRow->addWidget(m_addKey);
    lv->addLayout(addRow);
    m_addError = new QLabel(left);
    m_addError->setObjectName(QStringLiteral("addDeadKeyError"));
    m_addError->setWordWrap(true);
    m_addError->hide();
    lv->addWidget(m_addError);

    // Right: the selected dead key.
    m_detail = new QWidget(split);
    auto *rv = new QVBoxLayout(m_detail);
    rv->setContentsMargins(0, 0, 0, 0);
    auto *head = new QHBoxLayout;
    m_display = new QLabel(m_detail);
    QFont big = ui::font(ui::Title);
    big.setPointSizeF(big.pointSizeF() * 1.5);
    m_display->setFont(big);
    m_title = new QLabel(m_detail);
    m_title->setObjectName(QStringLiteral("deadKeyTitle"));
    m_title->setFont(ui::font(ui::Title));
    auto *removeKey = new QPushButton(tr("Remove Dead Key"), m_detail);
    removeKey->setObjectName(QStringLiteral("removeDeadKey"));
    head->addWidget(m_display);
    head->addWidget(m_title, 1);
    head->addWidget(removeKey);
    rv->addLayout(head);

    auto *form = new QFormLayout;
    m_spacing = new QLineEdit(m_detail);
    m_spacing->setObjectName(QStringLiteral("deadKeySpacing"));
    m_spacing->setAccessibleName(tr("Stands for")); // its label sits in a cell with the picker button
    m_name = new QLineEdit(m_detail);
    m_name->setObjectName(QStringLiteral("deadKeyName"));
    m_name->setPlaceholderText(tr("e.g. ACUTE ACCENT"));
    m_noMatch = new QComboBox(m_detail);
    m_noMatch->setObjectName(QStringLiteral("deadKeyNoMatch"));
    m_noMatch->addItem(tr("Type the dead key's character, then the key (default)"), QStringLiteral("emitBoth"));
    m_noMatch->addItem(tr("Type only the next key"), QStringLiteral("emitText"));
    m_noMatch->addItem(tr("Type only the dead key's character"), QStringLiteral("emitSpacing"));
    m_noMatch->addItem(tr("Type nothing"), QStringLiteral("emitNothing"));
    auto *spacingLabel = new QLabel(tr("&Stands for"), m_detail);
    spacingLabel->setBuddy(m_spacing);
    form->addRow(CharPicker::labelCell(spacingLabel, m_spacing, CharPicker::Text, m_detail), m_spacing);
    form->addRow(tr("&Name"), m_name);
    form->addRow(tr("No &match"), m_noMatch);
    rv->addLayout(form);

    m_entriesHeading = new QLabel(m_detail);
    m_entriesHeading->setFont(ui::font(ui::Subtitle));
    auto *entriesHead = new QHBoxLayout;
    entriesHead->addWidget(m_entriesHeading, 1);
    rv->addLayout(entriesHead);
    m_table = new QTableWidget(0, 3, m_detail);
    m_table->setObjectName(QStringLiteral("deadKeyEntries"));
    m_table->setAccessibleName(tr("Compositions"));
    m_table->setHorizontalHeaderLabels({tr("Next key"), tr("Result"), QString()});
    m_table->horizontalHeader()->setSectionResizeMode(BaseColumn, QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(ResultColumn, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(NoteColumn, QHeaderView::ResizeToContents);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                             | QAbstractItemView::AnyKeyPressed);
    m_table->setTabKeyNavigation(false);
    QFont entryFont = font();
    entryFont.setPointSizeF(entryFont.pointSizeF() * 1.2);
    m_table->setFont(entryFont);
    auto *del = new QAction(tr("Remove Composition"), m_table);
    del->setShortcut(QKeySequence::Delete);
    del->setShortcutContext(Qt::WidgetShortcut);
    m_table->addAction(del);
    rv->addWidget(m_table, 1);

    auto *entryRow = new QHBoxLayout;
    m_newBase = new QLineEdit(m_detail);
    m_newBase->setObjectName(QStringLiteral("newEntryBase"));
    m_newBase->setPlaceholderText(tr("next key, e.g. e"));
    m_newBase->setAccessibleName(tr("New composition: next key"));
    auto *arrow = new QLabel(QStringLiteral("→"), m_detail);
    m_newResult = new QLineEdit(m_detail);
    m_newResult->setObjectName(QStringLiteral("newEntryResult"));
    m_newResult->setPlaceholderText(tr("result, e.g. é"));
    m_newResult->setAccessibleName(tr("New composition: result"));
    m_addEntry = new QPushButton(tr("Add Composition"), m_detail);
    m_addEntry->setObjectName(QStringLiteral("addEntry"));
    m_removeEntry = new QPushButton(tr("Remove Composition"), m_detail);
    m_removeEntry->setObjectName(QStringLiteral("removeEntry"));
    entryRow->addWidget(m_newBase);
    entryRow->addWidget(arrow);
    entryRow->addWidget(m_newResult, 1);
    CharPicker::attach(m_newBase, CharPicker::Text);
    entryRow->addWidget(CharPicker::button(m_newResult, CharPicker::Text, m_detail));
    entryRow->addWidget(m_addEntry);
    entriesHead->addWidget(m_removeEntry);
    rv->addLayout(entryRow);

    split->addWidget(left);
    split->addWidget(m_detail);
    split->setStretchFactor(1, 1);
    split->setSizes({230, 600});

    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!m_syncing && row >= 0)
            setCurrent(m_list->item(row)->data(Qt::UserRole).toString());
    });
    connect(m_addKey, &QPushButton::clicked, this, &DeadKeysPage::addDeadKey);
    connect(m_newId, &QLineEdit::returnPressed, this, &DeadKeysPage::addDeadKey);
    connect(m_newSpacing, &QLineEdit::returnPressed, this, &DeadKeysPage::addDeadKey);
    connect(removeKey, &QPushButton::clicked, this, [this] { m_doc->removeDeadKey(m_current); });
    connect(m_spacing, &QLineEdit::editingFinished, this, [this] {
        const QVariantMap info = m_doc->deadKeyInfo(m_current);
        const QString text = m_spacing->text();
        m_spacing->setModified(false);
        if (!text.isEmpty() && text != info.value(QStringLiteral("spacing")).toString())
            m_doc->setValueAt(info.value(QStringLiteral("pointer")).toString() + QStringLiteral("/spacing"), text,
                              tr("Edit dead key %1").arg(m_current));
    });
    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        const QVariantMap info = m_doc->deadKeyInfo(m_current);
        const QString text = m_name->text();
        m_name->setModified(false);
        const QString ptr = info.value(QStringLiteral("pointer")).toString() + QStringLiteral("/name");
        if (text == info.value(QStringLiteral("name")).toString())
            return;
        if (text.isEmpty())
            m_doc->removeAt(ptr, tr("Rename dead key %1").arg(m_current));
        else
            m_doc->setValueAt(ptr, text, tr("Rename dead key %1").arg(m_current));
    });
    connect(m_noMatch, &QComboBox::activated, this, [this](int i) {
        const QVariantMap info = m_doc->deadKeyInfo(m_current);
        const QString value = m_noMatch->itemData(i).toString();
        const QString ptr = info.value(QStringLiteral("pointer")).toString() + QStringLiteral("/noMatch");
        if (value == info.value(QStringLiteral("noMatch")).toString() && (value != QLatin1String("emitBoth") || !m_doc->exists(ptr)))
            return;
        if (value == QLatin1String("emitBoth"))
            m_doc->removeAt(ptr, tr("Dead key %1: default no-match").arg(m_current));
        else
            m_doc->setValueAt(ptr, value, tr("Dead key %1: no-match").arg(m_current));
    });
    connect(m_table, &QTableWidget::itemChanged, this, &DeadKeysPage::entryEdited);
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row) {
        if (!m_syncing)
            m_focusEntry = row;
        m_removeEntry->setEnabled(row >= 0);
    });
    connect(del, &QAction::triggered, this, &DeadKeysPage::removeEntry);
    connect(m_removeEntry, &QPushButton::clicked, this, &DeadKeysPage::removeEntry);
    connect(m_newBase, &QLineEdit::returnPressed, m_newResult, [this] { m_newResult->setFocus(); });
    connect(m_newResult, &QLineEdit::returnPressed, this, &DeadKeysPage::addEntry);
    connect(m_addEntry, &QPushButton::clicked, this, &DeadKeysPage::addEntry);
    for (QLineEdit *e : {m_newId, m_newSpacing, m_newBase, m_newResult})
        connect(e, &QLineEdit::textChanged, this, [this] {
            m_addKey->setEnabled(!m_newId->text().isEmpty() && !m_newSpacing->text().isEmpty());
            m_addEntry->setEnabled(!m_newBase->text().isEmpty() && !m_newResult->text().isEmpty());
        });
    m_addKey->setEnabled(false);
    m_addEntry->setEnabled(false);

    connect(doc, &KblDocument::changed, this, &DeadKeysPage::sync);
    connect(doc, &KblDocument::loadedChanged, this, &DeadKeysPage::sync);
    sync();
}

void DeadKeysPage::select(const QString &pointer)
{
    const QStringList t = m_doc->splitPointer(pointer);
    if (t.size() >= 2 && m_doc->deadKeyIds().contains(t[1]))
        setCurrent(t[1]);
    m_focusEntry = t.size() >= 4 && t[2] == QLatin1String("entries") ? t[3].toInt() : -1;
    if (m_focusEntry >= 0 && m_focusEntry < m_table->rowCount()) {
        m_table->setCurrentCell(m_focusEntry, BaseColumn);
        m_table->scrollToItem(m_table->item(m_focusEntry, BaseColumn));
        m_table->setFocus(Qt::OtherFocusReason);
    } else {
        m_list->setFocus(Qt::OtherFocusReason);
    }
}

void DeadKeysPage::setCurrent(const QString &id)
{
    if (id == m_current)
        return;
    m_current = id;
    m_focusEntry = -1;
    sync();
}

void DeadKeysPage::sync()
{
    const QStringList ids = m_doc->loaded() ? m_doc->deadKeyIds() : QStringList();
    if (!ids.contains(m_current)) {
        m_current = ids.value(0);
        m_focusEntry = -1;
    }
    syncList();
    syncDetail();
}

void DeadKeysPage::syncList()
{
    m_syncing = true;
    const QStringList ids = m_doc->loaded() ? m_doc->deadKeyIds() : QStringList();
    m_list->clear();
    for (const QString &id : ids) {
        const QVariantMap info = m_doc->deadKeyInfo(id);
        auto *item = new QListWidgetItem(QStringLiteral("%1   %2  (%3)")
                                             .arg(info.value(QStringLiteral("display")).toString(), id)
                                             .arg(info.value(QStringLiteral("count")).toInt()),
                                         m_list);
        item->setData(Qt::UserRole, id);
        item->setData(Qt::AccessibleTextRole, tr("%1, %n compositions", nullptr, info.value(QStringLiteral("count")).toInt()).arg(id));
        if (id == m_current)
            m_list->setCurrentItem(item);
    }
    m_empty->setVisible(ids.isEmpty());
    m_syncing = false;
}

void DeadKeysPage::syncDetail()
{
    m_detail->setVisible(!m_current.isEmpty());
    if (m_current.isEmpty())
        return;
    const QVariantMap info = m_doc->deadKeyInfo(m_current);
    m_display->setText(info.value(QStringLiteral("display")).toString());
    m_title->setText(m_current);
    if (!m_spacing->hasFocus() || !m_spacing->isModified())
        m_spacing->setText(info.value(QStringLiteral("spacing")).toString());
    m_spacing->setEnabled(info.value(QStringLiteral("spacingKind")).toString() == QLatin1String("text"));
    if (!m_name->hasFocus() || !m_name->isModified())
        m_name->setText(info.value(QStringLiteral("name")).toString());
    m_noMatch->setCurrentIndex(qMax(0, m_noMatch->findData(info.value(QStringLiteral("noMatch")))));

    m_entries = m_doc->deadKeyEntries(m_current);
    m_entriesHeading->setText(tr("Compositions (%1)").arg(m_entries.size()));
    m_syncing = true;
    const int row = m_table->currentRow(), col = qMax(0, m_table->currentColumn());
    m_table->setRowCount(int(m_entries.size()));
    for (int i = 0; i < int(m_entries.size()); ++i) {
        const QVariantMap e = m_entries[i].toMap();
        auto cell = [](const QString &text, bool editable) {
            auto *item = new QTableWidgetItem(text);
            Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
            if (editable)
                f |= Qt::ItemIsEditable;
            item->setFlags(f);
            return item;
        };
        m_table->setItem(i, BaseColumn, cell(e.value(QStringLiteral("base")).toString(),
                                             e.value(QStringLiteral("baseKind")).toString() == QLatin1String("text")));
        m_table->setItem(i, ResultColumn, cell(e.value(QStringLiteral("result")).toString(),
                                               e.value(QStringLiteral("resultKind")).toString() == QLatin1String("text")));
        m_table->setItem(i, NoteColumn, cell(e.value(QStringLiteral("resultKind")).toString() == QLatin1String("deadKey")
                                                 ? tr("chains to") : QString(), false));
    }
    if (m_focusEntry >= 0 && m_focusEntry < m_table->rowCount())
        m_table->setCurrentCell(m_focusEntry, col);
    else if (row >= 0 && row < m_table->rowCount())
        m_table->setCurrentCell(row, col);
    m_removeEntry->setEnabled(m_table->currentRow() >= 0);
    m_syncing = false;
}

void DeadKeysPage::entryEdited(QTableWidgetItem *item)
{
    if (m_syncing || item->column() == NoteColumn)
        return;
    const QVariantMap e = m_entries.value(item->row()).toMap();
    QString base = e.value(QStringLiteral("base")).toString(), result = e.value(QStringLiteral("result")).toString();
    (item->column() == BaseColumn ? base : result) = item->text();
    if (base == e.value(QStringLiteral("base")).toString() && result == e.value(QStringLiteral("result")).toString())
        return;
    const QString id = m_current;
    const int index = e.value(QStringLiteral("index")).toInt();
    // After the item view has finished committing: the edit rebuilds the table.
    QTimer::singleShot(0, this, [this, id, index, base, result] { m_doc->setDeadKeyEntry(id, index, base, result); });
}

void DeadKeysPage::addDeadKey()
{
    if (m_newId->text().isEmpty() || m_newSpacing->text().isEmpty())
        return;
    const QString id = m_newId->text();
    const QString err = m_doc->addDeadKey(id, m_newSpacing->text());
    m_addError->setText(err);
    m_addError->setVisible(!err.isEmpty());
    if (!err.isEmpty())
        return;
    m_newId->clear();
    m_newSpacing->clear();
    setCurrent(id);
}

void DeadKeysPage::addEntry()
{
    if (m_current.isEmpty() || m_newBase->text().isEmpty() || m_newResult->text().isEmpty())
        return;
    m_doc->addDeadKeyEntry(m_current, m_newBase->text(), m_newResult->text());
    m_newBase->clear();
    m_newResult->clear();
    m_newBase->setFocus();
}

void DeadKeysPage::removeEntry()
{
    const int row = m_table->currentRow();
    if (row < 0 || row >= int(m_entries.size()))
        return;
    m_doc->removeDeadKeyEntry(m_current, m_entries[row].toMap().value(QStringLiteral("index")).toInt());
}

} // namespace kbl
