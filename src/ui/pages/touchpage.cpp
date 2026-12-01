#include "touchpage.h"

#include "cli.h"
#include "kbldocument.h"
#include "ui/icons.h"
#include "ui/ui.h"
#include "ui/pages/touchkeypanel.h"
#include "ui/views/touchdeckview.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QRegularExpressionValidator>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>

namespace kbl {

namespace {

constexpr int kNarrow = 560; // below this width the key panel goes below the keys

QTabBar *makeTabs(const char *name, const QString &accessible, QWidget *parent)
{
    auto *tabs = new ui::SelectorTabs(parent);
    tabs->setObjectName(QLatin1String(name));
    tabs->setAccessibleName(accessible);
    tabs->setUsesScrollButtons(true);
    tabs->setExpanding(false);
    tabs->setElideMode(Qt::ElideNone);
    tabs->setDrawBase(false);
    tabs->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    return tabs;
}

QToolButton *makeTool(const char *name, const QString &text, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setObjectName(QLatin1String(name));
    b->setText(text);
    b->setAccessibleName(text);
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    return b;
}

QLabel *subtle(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setForegroundRole(QPalette::PlaceholderText);
    return l;
}

void syncTabs(QTabBar *tabs, const QVariantList &items, int current, const QString &accessible)
{
    const QSignalBlocker block(tabs);
    while (tabs->count() > items.size())
        tabs->removeTab(tabs->count() - 1);
    for (int i = 0; i < items.size(); ++i) {
        const QString label = items[i].toMap().value(QStringLiteral("label")).toString();
        if (i >= tabs->count())
            tabs->addTab(label);
        else if (tabs->tabText(i) != label)
            tabs->setTabText(i, label);
        tabs->setAccessibleTabName(i, accessible.arg(label));
    }
    if (current < tabs->count())
        tabs->setCurrentIndex(current);
}

void selectData(QComboBox *box, const QString &value)
{
    const QSignalBlocker block(box);
    box->setCurrentIndex(qMax(0, box->findData(value)));
}

} // namespace

TouchPage::TouchPage(KblDocument *doc, Cli *cli, QWidget *parent) : Page(parent), m_doc(doc), m_cli(cli)
{
    auto *outer = new QVBoxLayout(this);

    // No touch layout yet: derive one from the hardware layers (the yakbd tool's rule), or start one.
    m_empty = new QWidget(this);
    m_empty->setObjectName(QStringLiteral("touchEmpty"));
    {
        auto *v = new QVBoxLayout(m_empty);
        v->addStretch(1);
        auto *title = new QLabel(tr("No touch layout"), m_empty);
        title->setFont(ui::font(ui::Title));
        v->addWidget(title);
        auto *text = subtle(tr("On-screen keyboards are built from touch layer sets. Without one, the on-screen targets "
                               "derive a layout from the hardware layers by their own rule; Derive from Hardware writes "
                               "that layout into the file so that you can change it."),
                            m_empty);
        text->setWordWrap(true);
        text->setMaximumWidth(520);
        v->addWidget(text);
        auto *buttons = new QHBoxLayout;
        m_derive = new QPushButton(tr("Derive from Hardware"), m_empty);
        m_derive->setObjectName(QStringLiteral("deriveTouch"));
        m_derive->setDefault(true);
        connect(m_derive, &QPushButton::clicked, m_cli, [this] { m_cli->deriveTouch(); });
        buttons->addWidget(m_derive);
        auto *start = new QPushButton(tr("New Touch Layout"), m_empty);
        start->setObjectName(QStringLiteral("newTouchSet"));
        connect(start, &QPushButton::clicked, this, [this] {
            m_doc->addTouchSet();
            showSet(0);
        });
        buttons->addWidget(start);
        buttons->addStretch(1);
        v->addLayout(buttons);
        v->addStretch(2);
        connect(m_cli, &Cli::busyChanged, this, &TouchPage::syncDerive);
        connect(m_cli, &Cli::programChanged, this, &TouchPage::syncDerive);
    }
    outer->addWidget(m_empty);

    m_content = new QWidget(this);
    m_split = new QBoxLayout(QBoxLayout::LeftToRight, m_content);
    m_split->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_content);

    // The left column scrolls, so that the keys stay reachable at the smallest window size.
    auto *scroll = new QScrollArea(m_content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setFocusPolicy(Qt::NoFocus); // Tab goes to the fields; the area scrolls to the focused one
    auto *column = new QWidget(scroll);
    auto *left = new QVBoxLayout(column);
    left->setContentsMargins(0, 0, 0, 0);
    scroll->setWidget(column);
    m_split->addWidget(scroll, 1);

    // Sets: one per device class / orientation / width.
    {
        auto *bar = new QHBoxLayout;
        auto *label = subtle(tr("Set"), column);
        bar->addWidget(label);
        m_sets = makeTabs("touchSetRow", tr("Layer sets"), column);
        label->setBuddy(m_sets);
        bar->addWidget(m_sets, 1);
        auto *more = makeTool("touchSetMenuButton", tr("Set…"), column);
        more->setAccessibleName(tr("Layer set actions"));
        more->setPopupMode(QToolButton::InstantPopup);
        m_setMenu = new QMenu(more);
        more->setMenu(m_setMenu);
        QAction *add = m_setMenu->addAction(tr("Add Layer Set"));
        add->setObjectName(QStringLiteral("addTouchSet"));
        connect(add, &QAction::triggered, this, [this] {
            m_doc->addTouchSet();
            showSet(m_doc->touchSets().size() - 1);
        });
        QAction *remove = m_setMenu->addAction(tr("Remove This Layer Set"));
        remove->setObjectName(QStringLiteral("removeTouchSet"));
        connect(remove, &QAction::triggered, this, [this] {
            // The last set takes the touch member with it (an empty list means nothing).
            m_doc->removeAt(m_doc->touchSets().size() > 1 ? setPointer() : QStringLiteral("/touch"),
                            tr("Remove touch layer set"));
            showSet(0);
        });
        bar->addWidget(more);
        left->addLayout(bar);
        connect(m_sets, &QTabBar::currentChanged, this, [this](int i) {
            if (i >= 0)
                showSet(i);
        });
    }
    // The set's own choices.
    {
        auto *bar = new QHBoxLayout;
        m_deviceClass = new QComboBox(column);
        m_deviceClass->setObjectName(QStringLiteral("touchDeviceClass"));
        m_deviceClass->setAccessibleName(tr("Device class"));
        m_deviceClass->setToolTip(tr("A label for formats that sort layouts by device; which set a device uses depends on its width"));
        m_deviceClass->addItem(QString(), QString());
        m_deviceClass->addItem(tr("Phone"), QStringLiteral("phone"));
        m_deviceClass->addItem(tr("Tablet"), QStringLiteral("tablet"));
        connect(m_deviceClass, &QComboBox::activated, this, [this] {
            setMember(QStringLiteral("deviceClass"), m_deviceClass->currentData(), tr("Device class"));
        });
        bar->addWidget(m_deviceClass);
        m_orientation = new QComboBox(column);
        m_orientation->setObjectName(QStringLiteral("touchOrientation"));
        m_orientation->setAccessibleName(tr("Orientation"));
        m_orientation->addItem(tr("Both orientations"), QString());
        m_orientation->addItem(tr("Portrait"), QStringLiteral("portrait"));
        m_orientation->addItem(tr("Landscape"), QStringLiteral("landscape"));
        connect(m_orientation, &QComboBox::activated, this, [this] {
            setMember(QStringLiteral("orientation"), m_orientation->currentData(), tr("Orientation"));
        });
        bar->addWidget(m_orientation);
        auto *from = subtle(tr("From"), column);
        bar->addWidget(from);
        m_minWidth = new QLineEdit(column);
        m_minWidth->setObjectName(QStringLiteral("touchMinWidth"));
        m_minWidth->setAccessibleName(tr("Minimum device width in millimetres"));
        m_minWidth->setPlaceholderText(tr("any"));
        // Empty is accepted: it removes the member.
        m_minWidth->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("^$|[1-9]\\d{0,2}")), m_minWidth));
        m_minWidth->setMaximumWidth(64);
        from->setBuddy(m_minWidth);
        connect(m_minWidth, &QLineEdit::editingFinished, this, [this] {
            const QVariant have = m_doc->valueAt(setPointer() + QStringLiteral("/minDeviceWidth"));
            const QString text = m_minWidth->text();
            if (text != (have.isValid() ? QString::number(have.toInt()) : QString()))
                setMember(QStringLiteral("minDeviceWidth"), text.isEmpty() ? QVariant() : QVariant(text.toInt()),
                          tr("Minimum width"));
            m_minWidth->setModified(false);
        });
        bar->addWidget(m_minWidth);
        bar->addWidget(subtle(tr("mm wide"), column));
        m_systemRow = new QCheckBox(tr("Target adds the bottom row"), column);
        m_systemRow->setObjectName(QStringLiteral("touchSystemRow"));
        m_systemRow->setToolTip(tr("systemRow: the rows leave out next keyboard, layer switch, space and enter; the "
                                   "target adds its own bottom row"));
        connect(m_systemRow, &QCheckBox::clicked, this, [this](bool on) {
            setMember(QStringLiteral("systemRow"), on ? QVariant(true) : QVariant(), tr("System row"));
        });
        bar->addWidget(m_systemRow);
        m_preview = new QCheckBox(tr("Preview landscape"), column);
        m_preview->setObjectName(QStringLiteral("touchPreviewLandscape"));
        connect(m_preview, &QCheckBox::toggled, this, [this](bool on) {
            m_previewLandscape = on;
            reload();
        });
        bar->addWidget(m_preview);
        bar->addStretch(1);
        left->addLayout(bar);
    }
    // Layers of the set.
    {
        auto *bar = new QHBoxLayout;
        m_layers = makeTabs("touchLayerRow", tr("Layers"), column);
        bar->addWidget(m_layers, 1);
        auto *more = makeTool("touchLayerMenuButton", tr("Layer…"), column);
        more->setAccessibleName(tr("Layer actions"));
        more->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(more);
        more->setMenu(menu);
        QAction *add = menu->addAction(tr("Add Layer…"));
        add->setObjectName(QStringLiteral("addTouchLayer"));
        connect(add, &QAction::triggered, this, [this] { showAddLayer(true); });
        m_removeLayer = menu->addAction(tr("Remove This Layer"));
        m_removeLayer->setObjectName(QStringLiteral("removeTouchLayer"));
        connect(m_removeLayer, &QAction::triggered, this, [this] {
            const QString id = m_doc->valueAt(layerPointer() + QStringLiteral("/id")).toString();
            m_doc->removeAt(layerPointer(), tr("Remove layer %1").arg(id));
            showLayer(0);
        });
        bar->addWidget(more);
        auto *back = subtle(tr("After a key, back to"), column);
        bar->addWidget(back);
        m_returnLayer = new QComboBox(column);
        m_returnLayer->setObjectName(QStringLiteral("touchReturnLayer"));
        m_returnLayer->setAccessibleName(tr("Layer to return to after a key (one-shot layer)"));
        back->setBuddy(m_returnLayer);
        connect(m_returnLayer, &QComboBox::activated, this, [this] {
            const QString id = m_returnLayer->currentData().toString();
            m_doc->setValueAt(layerPointer() + QStringLiteral("/returnLayerId"), id.isEmpty() ? QVariant() : QVariant(id),
                              tr("Return layer"));
        });
        bar->addWidget(m_returnLayer);
        left->addLayout(bar);
        connect(m_layers, &QTabBar::currentChanged, this, [this](int i) {
            if (i >= 0)
                showLayer(i);
        });
    }
    // Add Layer asks for the new layer's id in place (no dialog): Enter adds, Escape or Cancel closes.
    {
        m_addLayerRow = new QWidget(column);
        m_addLayerRow->setObjectName(QStringLiteral("touchAddLayerRow"));
        auto *row = new QHBoxLayout(m_addLayerRow);
        row->setContentsMargins(0, 0, 0, 0);
        auto *label = new QLabel(tr("New layer id (for example shift, symbols)"), m_addLayerRow);
        row->addWidget(label);
        m_newLayerId = new QLineEdit(m_addLayerRow);
        m_newLayerId->setObjectName(QStringLiteral("touchNewLayerId"));
        m_newLayerId->setAccessibleName(tr("Layer id"));
        label->setBuddy(m_newLayerId);
        connect(m_newLayerId, &QLineEdit::returnPressed, this, &TouchPage::addLayer);
        row->addWidget(m_newLayerId, 1);
        auto *ok = new QPushButton(tr("Add"), m_addLayerRow);
        ok->setObjectName(QStringLiteral("touchNewLayerAdd"));
        connect(ok, &QPushButton::clicked, this, &TouchPage::addLayer);
        row->addWidget(ok);
        auto *cancel = new QPushButton(tr("Cancel"), m_addLayerRow);
        connect(cancel, &QPushButton::clicked, this, [this] { showAddLayer(false); });
        row->addWidget(cancel);
        m_newLayerProblem = new QLabel(m_addLayerRow);
        m_newLayerProblem->setObjectName(QStringLiteral("touchNewLayerProblem"));
        m_newLayerProblem->setForegroundRole(QPalette::Link);
        row->addWidget(m_newLayerProblem);
        m_addLayerRow->hide();
        left->addWidget(m_addLayerRow);
    }
    // Tools for the selected key's row (its height belongs to the key panel).
    {
        auto *bar = new QHBoxLayout;
        bar->addWidget(subtle(tr("Row"), column));
        m_addRowAbove = makeTool("touchAddRowAbove", tr("Add Row Above"), column);
        m_addRowBelow = makeTool("touchAddRowBelow", tr("Add Row Below"), column);
        m_moveRowUp = makeTool("touchMoveRowUp", tr("Move Row Up"), column);
        m_moveRowDown = makeTool("touchMoveRowDown", tr("Move Row Down"), column);
        m_removeRow = makeTool("touchRemoveRow", tr("Remove Row"), column);
        const std::pair<QToolButton *, const char *> icons[] = {
            {m_addRowAbove, "add_16_regular"}, {m_addRowBelow, "add_16_regular"}, {m_moveRowUp, "arrow_up_16_regular"},
            {m_moveRowDown, "arrow_down_16_regular"}, {m_removeRow, "dismiss_16_regular"}};
        for (const auto &[b, icon] : icons) {
            b->setIcon(ui::icon(QLatin1String(icon)));
            b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            bar->addWidget(b);
        }
        bar->addStretch(1);
        left->addLayout(bar);
        connect(m_addRowAbove, &QToolButton::clicked, this, [this] {
            const int r = selectedRow();
            m_doc->insertTouchRow(m_set, m_layer, r);
            selectPlace(r, 0);
        });
        connect(m_addRowBelow, &QToolButton::clicked, this, [this] {
            const int r = selectedRow();
            m_doc->insertTouchRow(m_set, m_layer, r + 1);
            selectPlace(r + 1, 0);
        });
        connect(m_moveRowUp, &QToolButton::clicked, this, [this] {
            const int r = selectedRow(), i = selectedIndex();
            m_doc->moveTouchRow(m_set, m_layer, r, r - 1);
            selectPlace(r - 1, i);
        });
        connect(m_moveRowDown, &QToolButton::clicked, this, [this] {
            const int r = selectedRow(), i = selectedIndex();
            m_doc->moveTouchRow(m_set, m_layer, r, r + 1);
            selectPlace(r + 1, i);
        });
        connect(m_removeRow, &QToolButton::clicked, this, [this] {
            const int r = selectedRow();
            m_doc->removeTouchRow(m_set, m_layer, r);
            selectPlace(qMin(r, m_deck->rowCount() - 1), 0);
        });
    }

    m_deck = new TouchDeckView(doc, column);
    m_deck->setObjectName(QStringLiteral("touchView"));
    left->addWidget(m_deck);
    connect(m_deck, &KeyDeck::selectedChanged, this, [this] {
        m_openedKey.clear();
        syncRowTools();
        emit placeChanged();
    });
    connect(m_deck, &KeyDeck::editRequested, this, &TouchPage::focusPanel);
    connect(m_deck, &TouchDeckView::moveRequested, this, [this](int row, int index, int toRow, int toIndex) {
        if (m_doc->moveTouchKey(m_set, m_layer, row, index, toRow, toIndex))
            selectPlace(toRow, toIndex);
    });

    // With systemRow the target adds its own bottom row (next keyboard, layer switch, space, enter): what it holds is
    // the target's, so the editor only marks its place.
    m_systemRowMark = subtle(tr("The target's own bottom row"), column);
    m_systemRowMark->setObjectName(QStringLiteral("touchSystemRowMark"));
    m_systemRowMark->setAccessibleName(tr("The target's own bottom row (system row)"));
    m_systemRowMark->setAlignment(Qt::AlignCenter);
    m_systemRowMark->setFrameShape(QFrame::StyledPanel);
    m_systemRowMark->setMinimumHeight(36);
    left->addWidget(m_systemRowMark);

    auto *legend = subtle(tr("…  long press    ×  multi-tap    ↗  flicks    →  switches layer. Drag a key to move it. "
                             "Widths are key units; the widest row fills the keyboard."),
                          column);
    legend->setWordWrap(true);
    left->addWidget(legend);
    left->addStretch(1);

    m_panelBox = createPanel();
    m_split->addWidget(m_panelBox);

    connect(doc, &KblDocument::changed, this, &TouchPage::reload);
    // Another document (opened, new or closed: its undo history is empty) starts on the first set with no key
    // selected; Save As keeps the place.
    connect(doc, &KblDocument::loadedChanged, this, [this] { showSet(0); });
    connect(doc, &KblDocument::filePathChanged, this, [this] {
        if (m_doc->undoStack()->count() == 0)
            showSet(0);
    });
    reload();
}

// The key panel: it reads setIndex(), layerIndex(), selectedRow(), selectedIndex() and placeId() (or openedKey()) on
// placeChanged(), and calls selectPlace() and openKey(). Enter on a key focuses the panel's first field.
QWidget *TouchPage::createPanel()
{
    auto *box = new QFrame(this);
    box->setObjectName(QStringLiteral("touchKeyPanelBox"));
    box->setFrameShape(QFrame::StyledPanel);
    auto *v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    m_panel = new TouchKeyPanel(m_doc, this, box);
    v->addWidget(m_panel, 1);
    connect(this, &TouchPage::placeChanged, this, &TouchPage::fitPanel); // after the panel shows the key
    return box;
}

void TouchPage::focusPanel()
{
    m_panel->focusFirst();
}

QString TouchPage::setPointer() const
{
    return QStringLiteral("/touch/%1").arg(m_set);
}

QString TouchPage::layerPointer() const
{
    return setPointer() + QStringLiteral("/layers/%1").arg(m_layer);
}

void TouchPage::setMember(const QString &member, const QVariant &value, const QString &label)
{
    const QVariant v = value.typeId() == QMetaType::QString && value.toString().isEmpty() ? QVariant() : value;
    m_doc->setValueAt(setPointer() + QLatin1Char('/') + member, v, label);
}

void TouchPage::reload()
{
    const int selRow = m_deck->selectedRow(), selIndex = m_deck->selectedIndex(); // before the deck reads the rows
    const QVariantList sets = m_doc->touchSets();
    const bool any = !sets.isEmpty();
    m_empty->setVisible(m_doc->loaded() && !any);
    m_content->setVisible(any);
    syncDerive();
    if (!any) {
        emit placeChanged();
        return;
    }
    if (m_set >= sets.size())
        m_set = int(sets.size()) - 1;
    syncTabs(m_sets, sets, m_set, tr("Layer set %1"));
    const QVariantMap set = sets[m_set].toMap();
    const QVariantList layers = m_doc->touchLayers(m_set);
    if (m_layer >= layers.size())
        m_layer = qMax(0, int(layers.size()) - 1);
    syncSet(set);
    syncLayers(layers);

    const QString orientation = set.value(QStringLiteral("orientation")).toString();
    const bool landscape = orientation == QLatin1String("landscape") || (orientation.isEmpty() && m_previewLandscape);
    m_deck->setKeyAspect(landscape ? 0.75 : set.value(QStringLiteral("shownClass")).toString() == QLatin1String("tablet") ? 0.95 : 1.35);
    m_deck->setLayer(m_set, m_layer);
    m_deck->refresh();
    // The selected place stays where it is; one past a row's end moves to its last key.
    if (selRow >= 0 && m_deck->selectedRow() < 0 && selRow < m_deck->rowCount() && m_deck->rowLength(selRow) > 0)
        m_deck->selectPlace(selRow, qMin(selIndex, m_deck->rowLength(selRow) - 1));
    m_systemRowMark->setVisible(set.value(QStringLiteral("systemRow")).toBool());
    syncRowTools();
    emit placeChanged();
}

void TouchPage::syncDerive()
{
    const bool hardware = m_doc->countAt(QStringLiteral("/hardware/layers")) > 0;
    m_derive->setEnabled(hardware && !m_cli->deriveTarget().isEmpty() && !m_cli->busy()
                         && !m_doc->exists(QStringLiteral("/touch")));
    m_derive->setToolTip(!hardware ? tr("The layout has no hardware layers")
                                   : tr("Needs a yakbd tool with an on-screen target (Android on-screen or iOS)"));
}

void TouchPage::syncSet(const QVariantMap &set)
{
    m_deviceClass->setItemText(0, set.value(QStringLiteral("shownClass")).toString() == QLatin1String("tablet")
                                      ? tr("Tablet (by width)")
                                      : tr("Phone (by width)"));
    selectData(m_deviceClass, set.value(QStringLiteral("deviceClass")).toString());
    const QString orientation = set.value(QStringLiteral("orientation")).toString();
    selectData(m_orientation, orientation);
    const QVariant width = set.value(QStringLiteral("minDeviceWidth"));
    // Text being typed stays; it belongs to this set (showSet drops it when the set changes).
    if (!(m_minWidth->hasFocus() && m_minWidth->isModified()))
        m_minWidth->setText(width.isValid() && !width.isNull() ? QString::number(width.toInt()) : QString());
    {
        const QSignalBlocker block(m_systemRow);
        m_systemRow->setChecked(set.value(QStringLiteral("systemRow")).toBool());
    }
    m_preview->setVisible(orientation.isEmpty());
}

void TouchPage::syncLayers(const QVariantList &layers)
{
    syncTabs(m_layers, layers, m_layer, tr("Layer %1"));
    m_removeLayer->setEnabled(layers.size() > 1);
    const QString own = layers.value(m_layer).toMap().value(QStringLiteral("id")).toString();
    const QString back = layers.value(m_layer).toMap().value(QStringLiteral("returnLayerId")).toString();
    const QSignalBlocker block(m_returnLayer);
    m_returnLayer->clear();
    m_returnLayer->addItem(tr("(stays)"), QString());
    for (const QVariant &v : layers) {
        const QString id = v.toMap().value(QStringLiteral("id")).toString();
        if (!id.isEmpty() && id != own)
            m_returnLayer->addItem(id, id);
    }
    if (!back.isEmpty() && m_returnLayer->findData(back) < 0)
        m_returnLayer->addItem(back, back); // names a layer that is not there: shown, so that it can be changed
    m_returnLayer->setCurrentIndex(qMax(0, m_returnLayer->findData(back)));
}

void TouchPage::syncRowTools()
{
    const int r = selectedRow(), rows = m_deck->rowCount();
    m_addRowAbove->setEnabled(r >= 0);
    m_addRowBelow->setEnabled(r >= 0);
    m_moveRowUp->setEnabled(r > 0);
    m_moveRowDown->setEnabled(r >= 0 && r < rows - 1);
    m_removeRow->setEnabled(r >= 0 && rows > 1);
}

void TouchPage::showSet(int set)
{
    m_minWidth->setModified(false);
    m_set = qMax(0, set);
    m_layer = 0;
    m_openedKey.clear();
    showAddLayer(false);
    m_deck->setSelected(QString());
    reload();
}

void TouchPage::showLayer(int layer)
{
    m_layer = qMax(0, layer);
    m_openedKey.clear();
    showAddLayer(false);
    m_deck->setSelected(QString());
    reload();
}

int TouchPage::selectedRow() const
{
    return m_deck->selectedRow();
}

int TouchPage::selectedIndex() const
{
    return m_deck->selectedIndex();
}

void TouchPage::selectPlace(int row, int index)
{
    const bool opened = !m_openedKey.isEmpty();
    m_openedKey.clear();
    const QString before = m_deck->selected();
    m_deck->selectPlace(row, index);
    if (opened && m_deck->selected() == before)
        emit placeChanged(); // the selection did not move, but the panel goes back to it
}

QString TouchPage::placeId() const
{
    const int r = selectedRow(), i = selectedIndex();
    return r >= 0 && i >= 0 ? m_doc->valueAt(layerPointer() + QStringLiteral("/rows/%1/%2").arg(r).arg(i)).toString()
                            : QString();
}

void TouchPage::openKey(const QString &id)
{
    const QString to = id == placeId() ? QString() : id;
    if (to == m_openedKey)
        return;
    m_openedKey = to;
    emit placeChanged();
}

void TouchPage::showAddLayer(bool show)
{
    m_newLayerProblem->clear();
    m_newLayerId->clear();
    m_addLayerRow->setVisible(show);
    if (show)
        m_newLayerId->setFocus(Qt::OtherFocusReason);
}

void TouchPage::addLayer()
{
    const QString problem = m_doc->addTouchLayer(m_set, m_newLayerId->text().trimmed());
    if (!problem.isEmpty()) {
        m_newLayerProblem->setText(problem);
        return;
    }
    showLayer(m_doc->touchLayers(m_set).size() - 1);
}

void TouchPage::select(const QString &pointer)
{
    const QStringList t = m_doc->splitPointer(pointer);
    const int sets = int(m_doc->touchSets().size());
    if (t.value(0) == QLatin1String("touch") && t.size() >= 2) {
        showSet(qBound(0, t[1].toInt(), qMax(0, sets - 1)));
        if (t.value(2) == QLatin1String("layers") && t.size() >= 4)
            showLayer(t[3].toInt());
        if (t.value(4) == QLatin1String("rows") && t.size() >= 6)
            selectPlace(t[5].toInt(), t.size() >= 7 ? t[6].toInt() : 0);
    } else if ((t.value(0) == QLatin1String("keys") || t.value(0) == QLatin1String("flicks")) && t.size() >= 2) {
        selectPlace(-1, -1);
        if (t[0] == QLatin1String("keys")) {
            openKey(t[1]);
        } else {
            // A flick has no page of its own: open the first key that uses it (its flicks are in the key panel).
            for (const QString &k : m_doc->keyIds())
                if (m_doc->valueAt(QStringLiteral("/keys/") + kbl::escapePointerToken(k) + QStringLiteral("/flickId"))
                        .toString() == t[1]) {
                    openKey(k);
                    break;
                }
        }
    }
    m_deck->setFocus(Qt::OtherFocusReason);
}

void TouchPage::resizeEvent(QResizeEvent *event)
{
    Page::resizeEvent(event);
    fitPanel();
}

void TouchPage::changeEvent(QEvent *event)
{
    Page::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        QTimer::singleShot(0, this, &TouchPage::fitPanel); // once the children have the new font too
}

void TouchPage::fitPanel()
{
    m_panel->updateGeometry(); // its content sits in a scroll area: a change there does not reach the box by itself
    const bool wide = width() >= kNarrow;
    m_split->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    if (wide) {
        m_panelBox->setMinimumHeight(0);
        // Never narrower than the panel's fields need (larger fonts, a wider style): the keys beside it scroll.
        m_panelBox->setFixedWidth(qMax(m_panelBox->minimumSizeHint().width(), qBound(240, int(width() * 0.32), 360)));
    } else {
        m_panelBox->setMinimumWidth(0);
        m_panelBox->setMaximumWidth(QWIDGETSIZE_MAX);
        m_panelBox->setMinimumHeight(220);
    }
}

} // namespace kbl
