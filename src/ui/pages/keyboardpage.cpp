#include "keyboardpage.h"

#include "appsettings.h"
#include "kbldocument.h"
#include "keypanel.h"
#include "ui/ui.h"
#include "ui/views/keydeckview.h"

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QTimer>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace kbl {

namespace {

// A key cap of the legend, drawn as the keyboard draws it.
class Swatch : public QWidget
{
public:
    Swatch(KeyDeck::Key key, QWidget *parent) : QWidget(parent), m_key(std::move(key)) { setFixedSize(24, 22); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        KeyDeck::paintCap(p, QRectF(rect()).adjusted(1, 1, -1, -1), m_key, 29, false, palette());
    }

private:
    KeyDeck::Key m_key;
};

} // namespace

KeyboardPage::KeyboardPage(KblDocument *doc, AppSettings *settings, QWidget *parent) : Page(parent), m_doc(doc)
{
    auto *outer = new QHBoxLayout(this);
    // The left column scrolls, so that the whole keyboard stays reachable in a small window.
    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("keyboardScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setFocusPolicy(Qt::NoFocus); // Tab goes to the tabs, the deck and the panel
    // A full-size keyboard is wider than the smallest window allows: the column scrolls sideways there.
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto *column = new QWidget(m_scroll);
    auto *left = new QVBoxLayout(column);
    left->setContentsMargins(0, 0, 0, 0);
    m_scroll->setWidget(column);
    outer->addWidget(m_scroll, 1);

    auto *bar = new QHBoxLayout;
    m_tabs = new ui::SelectorTabs(column);
    m_tabs->setObjectName(QStringLiteral("layerRow"));
    m_tabs->setAccessibleName(tr("Layers"));
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setExpanding(false);
    m_tabs->setElideMode(Qt::ElideNone);
    m_tabs->setDrawBase(false);
    m_tabs->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    bar->addWidget(m_tabs, 1);
    // Keys the layout does not use yet (F13-F24, the number pad, ...) are hidden until asked for; a key bound there
    // becomes part of the layout and stays. The box sits beside the layers, where it shows without scrolling.
    m_showAll = new QCheckBox(tr("Show all keys"), column);
    m_showAll->setObjectName(QStringLiteral("showAllKeys"));
    m_showAll->setToolTip(tr("Also show the keys of a full-size keyboard that this layout does not use yet, and the "
                             "positions it names only by scan code without binding them, to give them bindings"));
    m_showAll->setChecked(settings && settings->showAllKeys());
    bar->addWidget(m_showAll);
    m_allLayers = new QToolButton(column);
    m_allLayers->setObjectName(QStringLiteral("allLayersButton"));
    m_allLayers->setText(tr("All Layers…"));
    m_allLayers->setAccessibleName(tr("All layers"));
    m_allLayers->setPopupMode(QToolButton::InstantPopup);
    m_layerMenu = new QMenu(m_allLayers);
    m_layerMenu->setObjectName(QStringLiteral("layerMenu"));
    m_allLayers->setMenu(m_layerMenu);
    bar->addWidget(m_allLayers);
    left->addLayout(bar);
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int i) {
        if (i >= 0)
            setLayerIndex(i);
    });
    connect(m_layerMenu, &QMenu::aboutToShow, this, [this] {
        m_layerMenu->clear();
        for (const QVariant &v : m_doc->layers()) {
            const QVariantMap m = v.toMap();
            const int index = m.value(QStringLiteral("index")).toInt();
            const QString id = m.value(QStringLiteral("id")).toString();
            QAction *a = m_layerMenu->addAction(m.value(QStringLiteral("label")).toString()
                                                + (id.isEmpty() ? QString() : QStringLiteral("  (%1)").arg(id)));
            a->setCheckable(true);
            a->setChecked(index == m_layer);
            connect(a, &QAction::triggered, this, [this, index] { setLayerIndex(index); });
        }
    });

    m_noLayers = new QLabel(tr("This layout has no hardware layers. Add them in the JSON page (hardware.layers)."), column);
    m_noLayers->setWordWrap(true);
    left->addWidget(m_noLayers);

    m_deck = new KeyDeckView(doc, column);
    m_deck->setObjectName(QStringLiteral("keyboardView"));
    left->addWidget(m_deck);

    m_legend = new QWidget(column);
    auto *legend = new QHBoxLayout(m_legend);
    legend->setContentsMargins(0, 0, 0, 0);
    const auto addLegend = [&](KeyDeck::Key k, const QString &text) {
        legend->addWidget(new Swatch(std::move(k), m_legend));
        auto *l = new QLabel(text, m_legend);
        l->setWordWrap(true);
        legend->addWidget(l, 1);
    };
    KeyDeck::Key text, dead, fallback, none, modifier;
    text.label = QStringLiteral("a");
    dead.label = QStringLiteral("´");
    dead.dead = true;
    fallback.label = QStringLiteral("a");
    fallback.fallback = true;
    addLegend(text, tr("types text"));
    addLegend(dead, tr("dead key"));
    addLegend(fallback, tr("from the layer without Caps Lock"));
    addLegend(none, tr("no binding in this layer"));
    modifier.modifier = true;
    addLegend(modifier, tr("modifier key: held to choose a layer"));
    left->addWidget(m_legend);
    m_deck->setAllKeys(m_showAll->isChecked());
    connect(m_showAll, &QCheckBox::toggled, this, [this, settings](bool on) {
        m_deck->setAllKeys(on);
        if (settings)
            settings->setShowAllKeys(on);
        revealSelected();
    });
    left->addStretch(1);

    m_panelBox = new QFrame(this);
    static_cast<QFrame *>(m_panelBox)->setFrameShape(QFrame::StyledPanel);
    auto *pv = new QVBoxLayout(m_panelBox);
    pv->setContentsMargins(0, 0, 0, 0);
    m_panel = new KeyPanel(doc, m_panelBox);
    pv->addWidget(m_panel);
    outer->addWidget(m_panelBox);

    connect(m_deck, &KeyDeck::selectedChanged, this, [this](const QString &id) {
        m_panel->setTarget(m_layer, id);
        fitPanel();
        revealSelected();
    });
    connect(m_deck, &KeyDeck::editRequested, m_panel, &KeyPanel::focusBinding);
    connect(m_panel, &KeyPanel::selectLayer, this, &KeyboardPage::setLayerIndex);

    connect(doc, &KblDocument::changed, this, &KeyboardPage::reload);
    // Another document (opened, new or closed: its undo history is empty) starts on the first layer with no key
    // selected; Save As keeps both.
    const auto restart = [this] {
        m_layer = 0;
        m_deck->setSelected(QString());
        reload();
    };
    connect(doc, &KblDocument::loadedChanged, this, restart);
    connect(doc, &KblDocument::filePathChanged, this, [this, restart] {
        if (m_doc->undoStack()->count() == 0)
            restart();
        else if (m_layer >= m_doc->layers().size())
            setLayerIndex(0);
    });
    reload();
}

void KeyboardPage::reload()
{
    syncLayers();
    m_deck->setLayer(m_layer);
    m_deck->refresh();
    m_panel->setTarget(m_layer, m_deck->selected());
    m_panel->refresh();
}

void KeyboardPage::syncLayers()
{
    const QVariantList layers = m_doc->layers();
    const QSignalBlocker block(m_tabs);
    while (m_tabs->count() > layers.size())
        m_tabs->removeTab(m_tabs->count() - 1);
    for (int i = 0; i < layers.size(); ++i) {
        const QVariantMap m = layers[i].toMap();
        const QString label = m.value(QStringLiteral("label")).toString();
        if (i >= m_tabs->count())
            m_tabs->addTab(label);
        else if (m_tabs->tabText(i) != label)
            m_tabs->setTabText(i, label);
        const QString id = m.value(QStringLiteral("id")).toString();
        m_tabs->setTabToolTip(i, (id.isEmpty() ? QString() : tr("Layer “%1”: ").arg(id))
                                     + tr("%1, %2 binding(s)").arg(m.value(QStringLiteral("modifiers")).toString())
                                           .arg(m.value(QStringLiteral("count")).toInt()));
        m_tabs->setAccessibleTabName(i, tr("Layer %1").arg(label));
    }
    if (m_layer >= layers.size())
        m_layer = 0;
    if (!layers.isEmpty())
        m_tabs->setCurrentIndex(m_layer);
    const bool any = !layers.isEmpty();
    m_noLayers->setVisible(m_doc->loaded() && !any);
    m_tabs->setVisible(any);
    m_allLayers->setVisible(any);
    m_deck->setVisible(any);
    m_legend->setVisible(any);
    m_showAll->setVisible(any);
}

void KeyboardPage::setLayerIndex(int layer)
{
    const int count = m_doc->layers().size();
    layer = qBound(0, layer, qMax(0, count - 1));
    if (layer == m_layer && m_deck->layer() == layer)
        return;
    m_layer = layer;
    {
        const QSignalBlocker block(m_tabs);
        if (layer < m_tabs->count())
            m_tabs->setCurrentIndex(layer);
    }
    m_panel->setTarget(layer, m_deck->selected());
    m_deck->setLayer(layer);
}

QString KeyboardPage::selected() const
{
    return m_deck->selected();
}

void KeyboardPage::setSelected(const QString &position)
{
    m_deck->setSelected(position);
}

void KeyboardPage::select(const QString &pointer)
{
    const QStringList t = m_doc->splitPointer(pointer);
    if (t.value(0) == QLatin1String("hardware") && t.value(1) == QLatin1String("layers") && t.size() >= 3) {
        setLayerIndex(t[2].toInt());
        if (t.value(3) == QLatin1String("bindings") && t.size() >= 5)
            setSelected(t[4]);
    } else if (t.value(0) == QLatin1String("positions") && t.size() >= 2) {
        setSelected(t[1]);
    }
    m_deck->setFocus(Qt::OtherFocusReason);
}

void KeyboardPage::revealSelected()
{
    // Arrow keys and the panel select keys the window may have scrolled out of view.
    const QRect r = m_deck->keyRect(m_deck->indexOf(m_deck->selected()));
    if (r.isValid()) {
        const QPoint c = m_deck->mapTo(m_scroll->widget(), r.center());
        m_scroll->ensureVisible(c.x(), c.y(), r.width() / 2 + 8, r.height() / 2 + 8);
    }
}

void KeyboardPage::resizeEvent(QResizeEvent *event)
{
    Page::resizeEvent(event);
    fitPanel();
}

void KeyboardPage::changeEvent(QEvent *event)
{
    Page::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        QTimer::singleShot(0, this, &KeyboardPage::fitPanel); // once the children have the new font too
}

void KeyboardPage::fitPanel()
{
    m_panel->updateGeometry(); // its content sits in a scroll area: a change there does not reach the box by itself
    // 30 % of the page within 220..330, and never narrower than the panel's fields need (larger fonts, a wider
    // style, a long key name): the keyboard beside it scrolls instead.
    m_panelBox->setFixedWidth(qMax(m_panelBox->minimumSizeHint().width(), qBound(220, int(width() * 0.3), 330)));
}

} // namespace kbl
