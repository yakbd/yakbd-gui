#include "keydeck.h"

#include "ui/platform.h"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QStyle>
#include <QStyleOptionFocusRect>
#include <QToolTip>

namespace kbl {

namespace {

constexpr int kPad = 12; // around the keys, in pixels

} // namespace

// One key of a deck for assistive technology: a list item named "KeyQ, q", selectable, selected when it is the
// deck's selection. Keys are not QObjects, so the deck registers these and drops them when its keys change.
class KeyAccessible : public QAccessibleInterface, public QAccessibleActionInterface
{
public:
    KeyAccessible(KeyDeck *deck, int index) : m_deck(deck), m_index(index) {}

    void *interface_cast(QAccessible::InterfaceType t) override
    {
        return t == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface *>(this) : nullptr;
    }
    // Press (and Toggle, which some bridges use for selectable items) selects the key.
    QStringList actionNames() const override { return {pressAction(), toggleAction()}; }
    QStringList keyBindingsForAction(const QString &) const override { return {}; }
    void doAction(const QString &name) override
    {
        if (isValid() && (name == pressAction() || name == toggleAction()))
            m_deck->setSelected(m_deck->keys()[size_t(m_index)].id);
    }

    bool isValid() const override { return m_deck && m_index < int(m_deck->keys().size()); }
    QObject *object() const override { return nullptr; }
    QWindow *window() const override { return m_deck ? m_deck->window()->windowHandle() : nullptr; }
    QAccessibleInterface *parent() const override { return QAccessible::queryAccessibleInterface(m_deck); }
    QAccessibleInterface *child(int) const override { return nullptr; }
    QAccessibleInterface *childAt(int, int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *) const override { return -1; }
    QString text(QAccessible::Text t) const override
    {
        if (!isValid())
            return {};
        if (t == QAccessible::Name)
            return m_deck->accessibleKeyName(m_index);
        if (t == QAccessible::Description)
            return m_deck->keys()[size_t(m_index)].tip;
        return {};
    }
    void setText(QAccessible::Text, const QString &) override {}
    QRect rect() const override
    {
        if (!isValid())
            return {};
        const QRect r = m_deck->keyRect(m_index);
        return QRect(m_deck->mapToGlobal(r.topLeft()), r.size());
    }
    QAccessible::Role role() const override { return QAccessible::ListItem; }
    QAccessible::State state() const override
    {
        QAccessible::State s;
        s.selectable = true;
        s.focusable = true;
        if (!isValid()) {
            s.invalid = true;
            return s;
        }
        const bool sel = m_deck->keys()[size_t(m_index)].id == m_deck->selected();
        s.selected = sel;
        s.focused = sel && m_deck->hasFocus();
        s.invisible = !m_deck->isVisible();
        return s;
    }

private:
    QPointer<KeyDeck> m_deck;
    int m_index;
};

// The deck itself: a list whose children are its keys, with a single selection (UI Automation's Selection and
// SelectionItem patterns: a screen reader or a test can select a key without the mouse).
class KeyDeckAccessible : public QAccessibleWidget, public QAccessibleSelectionInterface
{
public:
    explicit KeyDeckAccessible(KeyDeck *deck) : QAccessibleWidget(deck, QAccessible::List) {}

    KeyDeck *deck() const { return static_cast<KeyDeck *>(widget()); }
    void *interface_cast(QAccessible::InterfaceType t) override
    {
        if (t == QAccessible::SelectionInterface)
            return static_cast<QAccessibleSelectionInterface *>(this);
        return QAccessibleWidget::interface_cast(t);
    }
    int selectedItemCount() const override { return deck()->indexOf(deck()->selected()) >= 0 ? 1 : 0; }
    QList<QAccessibleInterface *> selectedItems() const override
    {
        const int i = deck()->indexOf(deck()->selected());
        return i >= 0 ? QList<QAccessibleInterface *>{child(i)} : QList<QAccessibleInterface *>{};
    }
    bool select(QAccessibleInterface *item) override
    {
        const int i = indexOfChild(item);
        if (i < 0)
            return false;
        deck()->setSelected(deck()->keys()[size_t(i)].id);
        return true;
    }
    bool unselect(QAccessibleInterface *item) override
    {
        if (!isSelected(item))
            return false;
        deck()->setSelected(QString());
        return true;
    }
    bool selectAll() override { return false; } // one key at a time
    bool clear() override
    {
        deck()->setSelected(QString());
        return true;
    }
    int childCount() const override { return int(deck()->keys().size()); }
    QAccessibleInterface *child(int index) const override
    {
        return index >= 0 && index < childCount() ? deck()->childInterface(index) : nullptr;
    }
    int indexOfChild(const QAccessibleInterface *child) const override
    {
        for (int i = 0; i < int(deck()->m_childIds.size()); ++i)
            if (deck()->m_childIds[size_t(i)] && QAccessible::accessibleInterface(deck()->m_childIds[size_t(i)]) == child)
                return i;
        return -1;
    }
    QAccessibleInterface *childAt(int x, int y) const override
    {
        const int i = deck()->keyAt(deck()->mapFromGlobal(QPoint(x, y)));
        return i >= 0 ? child(i) : nullptr;
    }
    QAccessibleInterface *focusChild() const override
    {
        const int i = deck()->indexOf(deck()->selected());
        return deck()->hasFocus() && i >= 0 ? child(i) : nullptr;
    }
};

static QAccessibleInterface *deckFactory(const QString &, QObject *object)
{
    if (auto *deck = qobject_cast<KeyDeck *>(object))
        return new KeyDeckAccessible(deck);
    return nullptr;
}

KeyDeck::KeyDeck(QWidget *parent) : QWidget(parent)
{
    static const bool installed = [] {
        QAccessible::installFactory(deckFactory);
        return true;
    }();
    Q_UNUSED(installed)
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
}

KeyDeck::~KeyDeck()
{
    dropChildInterfaces();
}

int KeyDeck::indexOf(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    for (int i = 0; i < int(m_keys.size()); ++i)
        if (m_keys[size_t(i)].id == id)
            return i;
    return -1;
}

void KeyDeck::setSelected(const QString &id)
{
    if (id == m_selected)
        return;
    m_selected = id;
    update();
    notifySelection();
    emit selectedChanged(id);
}

void KeyDeck::setKeys(std::vector<Key> keys)
{
    bool sameIds = keys.size() == m_keys.size();
    for (size_t i = 0; sameIds && i < keys.size(); ++i)
        sameIds = keys[i].id == m_keys[i].id;
    if (!sameIds)
        dropChildInterfaces();
    m_keys = std::move(keys);
    m_hover = -1;
    updateGeometry();
    update();
    if (!sameIds && QAccessible::isActive()) {
        QAccessibleEvent ev(this, QAccessible::ObjectReorder);
        QAccessible::updateAccessibility(&ev);
    }
}

QSizeF KeyDeck::extent() const
{
    QRectF all;
    for (const Key &k : m_keys)
        all = all.united(k.rect2.isEmpty() ? k.rect : k.rect.united(k.rect2));
    return all.isValid() ? QSizeF(all.right(), all.bottom()) : QSizeF(1, 1);
}

qreal KeyDeck::unit() const
{
    const QSizeF e = extent();
    return qBound(20.0, (width() - 2 * kPad) / qMax(1.0, e.width()), 64.0);
}

QRect KeyDeck::keyRect(int index) const
{
    if (index < 0 || index >= int(m_keys.size()))
        return {};
    const Key &k = m_keys[size_t(index)];
    return toPixels(k.rect2.isEmpty() ? k.rect : k.rect.united(k.rect2)).toAlignedRect();
}

QRectF KeyDeck::toPixels(const QRectF &r) const
{
    const qreal u = unit();
    return QRectF(kPad + r.x() * u, kPad + r.y() * u, r.width() * u, r.height() * u);
}

bool KeyDeck::hits(int index, const QPoint &pos) const
{
    const Key &k = m_keys[size_t(index)];
    return toPixels(k.rect).toAlignedRect().contains(pos)
           || (!k.rect2.isEmpty() && toPixels(k.rect2).toAlignedRect().contains(pos));
}

int KeyDeck::keyAt(const QPoint &pos) const
{
    for (int i = 0; i < int(m_keys.size()); ++i)
        if (hits(i, pos))
            return i;
    return -1;
}

QString KeyDeck::accessibleKeyName(int index) const
{
    if (index < 0 || index >= int(m_keys.size()))
        return {};
    const Key &k = m_keys[size_t(index)];
    return k.label.isEmpty() ? k.id : k.id + QStringLiteral(", ") + k.label;
}

QSize KeyDeck::sizeHint() const
{
    const QSizeF e = extent();
    return QSize(int(e.width() * 48) + 2 * kPad, int(e.height() * 48) + 2 * kPad);
}

QSize KeyDeck::minimumSizeHint() const
{
    const QSizeF e = extent();
    return QSize(int(e.width() * 20) + 2 * kPad, int(e.height() * 20) + 2 * kPad);
}

int KeyDeck::heightForWidth(int w) const
{
    const QSizeF e = extent();
    const qreal u = qBound(20.0, (w - 2 * kPad) / qMax(1.0, e.width()), 64.0);
    return int(e.height() * u) + 2 * kPad;
}

void KeyDeck::paintCap(QPainter &p, const QRectF &r, const Key &k, qreal unit, bool selected, const QPalette &pal,
                       const QRectF &r2)
{
    // The cap's outline: one rounded rectangle, or the union of two (a two-row Enter), each shrunk the same way.
    const auto shape = [&](qreal l, qreal t, qreal rr, qreal b, qreal radius) {
        QPainterPath path;
        path.addRoundedRect(r.adjusted(l, t, rr, b), radius, radius);
        if (!r2.isEmpty()) {
            QPainterPath second;
            second.addRoundedRect(r2.adjusted(l, t, rr, b), radius, radius);
            path = path.united(second);
        }
        return path;
    };
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (k.absent && !k.modifier)
        p.setOpacity(0.55);
    const qreal radius = qMax(4.0, unit * 0.12);
    // A top face with a thin outline over a darker edge. Both are the fill blended towards the text colour, so the
    // cap stands out in every palette (Fusion light, where Mid is close to Button, and high contrast) alike.
    // WinUI3Style's fills are translucent (dark Button = white at a few percent): flatten them onto the deck's
    // background, or the edge below shows through and the blends below come out opaque white.
    const auto over = [](const QColor &c, const QColor &under) {
        const qreal a = c.alphaF();
        return QColor::fromRgbF(c.redF() * a + under.redF() * (1 - a), c.greenF() * a + under.greenF() * (1 - a),
                                c.blueF() * a + under.blueF() * (1 - a));
    };
    const QColor window = over(pal.color(QPalette::Window), Qt::black);
    const QColor deck = ui::highContrast() ? window : over(pal.color(QPalette::AlternateBase), window);
    const QColor fill = over(k.dead ? pal.color(QPalette::Base)
                             : k.modifier ? pal.color(QPalette::Window)
                                          : pal.color(QPalette::Button), deck);
    const auto towardsText = [&](qreal amount) {
        const QColor a = fill, b = pal.color(QPalette::ButtonText);
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * amount, a.greenF() + (b.greenF() - a.greenF()) * amount,
                                a.blueF() + (b.blueF() - a.blueF()) * amount);
    };
    p.setPen(Qt::NoPen);
    p.setBrush(selected ? pal.color(QPalette::Highlight) : towardsText(0.45));
    p.drawPath(shape(0, 0, 0, 0, radius));
    const qreal edge = qMax(2.0, unit * 0.06);
    const QRectF face = selected ? r.adjusted(2, 2, -2, -2) : r.adjusted(0, 0, 0, -edge);
    p.setBrush(fill);
    if (k.dead)
        p.setPen(QPen(pal.color(QPalette::Link), 1.5, Qt::DashLine));
    else if (!selected)
        p.setPen(QPen(towardsText(ui::highContrast() ? 1.0 : 0.3), 1)); // a contrast theme: the outline in full
    p.drawPath(selected ? shape(2.5, 2.5, -2.5, -2.5, radius - 1) : shape(0.5, 0.5, -0.5, -edge - 0.5, radius - 1));

    const QColor text = k.dead ? pal.color(QPalette::Link)
                        : k.fallback ? pal.color(QPalette::PlaceholderText)
                                     : pal.color(QPalette::ButtonText);
    QFont f = p.font();
    const bool small = k.modifier || k.name || k.label.size() > 2;
    f.setPixelSize(qMax(7, int(unit * (small ? 0.24 : 0.40))));
    f.setItalic(k.fallback);
    p.setFont(f);
    QFontMetricsF fm(f);
    const QRectF labelRect = face.adjusted(3, unit * 0.08, -3, 0);
    p.setPen(text);
    p.drawText(labelRect, Qt::AlignCenter, fm.elidedText(k.label, Qt::ElideRight, labelRect.width()));

    QFont sf = p.font();
    sf.setItalic(false);
    sf.setPixelSize(qMax(8, qMin(11, int(unit * 0.17))));
    p.setFont(sf);
    QFontMetricsF sm(sf);
    if (unit >= 30 && !k.modifier && !k.corner.isEmpty()) {
        p.setPen(pal.color(QPalette::PlaceholderText));
        const QRectF cr(face.left() + 4, face.top() + 2, face.width() - 8, sm.height());
        // The whole name when it fits, else its short form (a cut name such as "Nump…" says nothing).
        const QString corner = sm.horizontalAdvance(k.corner) <= cr.width() || k.cornerShort.isEmpty() ? k.corner : k.cornerShort;
        p.drawText(cr, Qt::AlignLeft | Qt::AlignTop, sm.elidedText(corner, Qt::ElideRight, cr.width()));
    }
    if (unit >= 36 && !k.mark.isEmpty()) {
        p.setPen(k.dead ? pal.color(QPalette::Link) : pal.color(QPalette::PlaceholderText));
        const QRectF mr(face.left() + 4, face.top() + 2, face.width() - 8, sm.height());
        p.drawText(mr, Qt::AlignRight | Qt::AlignTop, k.mark);
    }
    p.restore();
}

void KeyDeck::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    p.setPen(Qt::NoPen);
    // A contrast theme's palette has no system colour for AlternateBase (Qt derives a grey): the window colour then.
    p.setBrush(pal.color(ui::highContrast() ? QPalette::Window : QPalette::AlternateBase));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
    const qreal u = unit();
    const int sel = indexOf(m_selected);
    for (int i = 0; i < int(m_keys.size()); ++i) {
        const Key &k = m_keys[size_t(i)];
        QRectF r = toPixels(k.rect).toAlignedRect();
        QRectF r2 = k.rect2.isEmpty() ? QRectF() : QRectF(toPixels(k.rect2).toAlignedRect());
        if (i == m_hover && i != sel) {
            r.translate(0, -1);
            r2.translate(0, -1);
        }
        paintCap(p, r, k, u, i == sel, pal, r2);
    }
    if (hasFocus()) {
        QStyleOptionFocusRect o;
        o.initFrom(this);
        o.rect = sel >= 0 ? keyRect(sel).adjusted(-3, -3, 3, 3) : rect().adjusted(2, 2, -2, -2);
        o.backgroundColor = pal.color(QPalette::AlternateBase);
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &o, &p, this);
    }
}

void KeyDeck::keyPressEvent(QKeyEvent *event)
{
    int dr = 0, dc = 0;
    switch (event->key()) {
    case Qt::Key_Left: dc = -1; break;
    case Qt::Key_Right: dc = 1; break;
    case Qt::Key_Up: dr = -1; break;
    case Qt::Key_Down: dr = 1; break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!m_selected.isEmpty())
            emit editRequested();
        return;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    const QString to = moveFrom(m_selected, dr, dc);
    if (!to.isEmpty())
        setSelected(to);
}

void KeyDeck::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);
    const int i = keyAt(event->position().toPoint());
    if (i >= 0)
        setSelected(m_keys[size_t(i)].id);
}

void KeyDeck::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int i = keyAt(event->position().toPoint());
    if (i >= 0) {
        setSelected(m_keys[size_t(i)].id);
        emit editRequested();
    }
}

void KeyDeck::mouseMoveEvent(QMouseEvent *event)
{
    const int i = keyAt(event->position().toPoint());
    if (i != m_hover) {
        m_hover = i;
        update();
    }
}

void KeyDeck::leaveEvent(QEvent *)
{
    if (m_hover >= 0) {
        m_hover = -1;
        update();
    }
}

bool KeyDeck::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        const int i = keyAt(help->pos());
        if (i >= 0 && !m_keys[size_t(i)].tip.isEmpty())
            QToolTip::showText(help->globalPos(), m_keys[size_t(i)].tip, this, keyRect(i));
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

void KeyDeck::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    update();
    notifySelection();
}

void KeyDeck::focusOutEvent(QFocusEvent *event)
{
    QWidget::focusOutEvent(event);
    update();
}

QAccessibleInterface *KeyDeck::childInterface(int index)
{
    if (index < 0 || index >= int(m_keys.size()))
        return nullptr;
    if (m_childIds.size() < m_keys.size())
        m_childIds.resize(m_keys.size(), 0);
    unsigned &id = m_childIds[size_t(index)];
    if (!id)
        id = QAccessible::registerAccessibleInterface(new KeyAccessible(this, index));
    return QAccessible::accessibleInterface(id);
}

void KeyDeck::dropChildInterfaces()
{
    for (unsigned id : m_childIds)
        if (id)
            QAccessible::deleteAccessibleInterface(id);
    m_childIds.clear();
}

void KeyDeck::notifySelection()
{
    if (!QAccessible::isActive())
        return;
    const int i = indexOf(m_selected);
    if (i < 0)
        return;
    QAccessibleEvent sel(this, QAccessible::Selection);
    sel.setChild(i);
    QAccessible::updateAccessibility(&sel);
    if (hasFocus()) {
        QAccessibleEvent focus(this, QAccessible::Focus);
        focus.setChild(i);
        QAccessible::updateAccessibility(&focus);
    }
}

} // namespace kbl
