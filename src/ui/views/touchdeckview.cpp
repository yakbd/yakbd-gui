#include "touchdeckview.h"

#include "kbldocument.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

namespace kbl {

namespace {

constexpr qreal kInset = 0.04; // around each key, in key units

QString describe(const QVariantMap &k, const QString &kind)
{
    const QString id = k.value(QStringLiteral("id")).toString();
    const QString label = k.value(QStringLiteral("label")).toString();
    QStringList parts{id + (!label.isEmpty() && label != id ? QStringLiteral(": ") + label : QString())};
    if (kind == QLatin1String("gap"))
        parts << TouchDeckView::tr("gap");
    if (kind == QLatin1String("missing"))
        parts << TouchDeckView::tr("not defined");
    if (const QString hint = k.value(QStringLiteral("hint")).toString(); !hint.isEmpty())
        parts << TouchDeckView::tr("hint %1").arg(hint);
    if (const QString l = k.value(QStringLiteral("layerId")).toString(); !l.isEmpty() && kind != QLatin1String("layer"))
        parts << TouchDeckView::tr("switches to %1").arg(l);
    if (const int n = k.value(QStringLiteral("longPress")).toInt(); n > 0)
        parts << TouchDeckView::tr("%n long-press choice(s)", nullptr, n);
    if (const int n = k.value(QStringLiteral("multiTap")).toInt(); n > 0)
        parts << TouchDeckView::tr("%n multi-tap key(s)", nullptr, n);
    if (k.value(QStringLiteral("flick")).toBool())
        parts << TouchDeckView::tr("flicks");
    return parts.join(QStringLiteral(", "));
}

} // namespace

TouchDeckView::TouchDeckView(KblDocument *doc, QWidget *parent) : KeyDeck(parent), m_doc(doc)
{
    setAccessibleName(tr("Touch layout"));
    refresh();
}

void TouchDeckView::setLayer(int set, int layer)
{
    if (set == m_set && layer == m_layer)
        return;
    m_set = set;
    m_layer = layer;
    refresh();
}

void TouchDeckView::setKeyAspect(qreal aspect)
{
    if (qFuzzyCompare(aspect, m_aspect))
        return;
    m_aspect = aspect;
    refresh();
}

QString TouchDeckView::placeName(int row, int index)
{
    return tr("Row %1 key %2").arg(row + 1).arg(index + 1);
}

QString TouchDeckView::accessibleKeyName(int index) const
{
    if (index < 0 || index >= int(keys().size()))
        return {};
    const Key &k = keys()[size_t(index)];
    return k.label.isEmpty() ? k.id : k.label + QStringLiteral(", ") + k.id;
}

void TouchDeckView::refresh()
{
    endDrag(); // the keys change under a drag (undo by keyboard): it ends
    std::vector<Key> keys;
    m_rows.clear();
    const QVariantMap layout = m_doc->touchLayout(m_set, m_layer);
    for (const QVariant &rv : layout.value(QStringLiteral("rows")).toList()) {
        const QVariantMap row = rv.toMap();
        const qreal y = row.value(QStringLiteral("y")).toDouble() * m_aspect;
        const qreal h = row.value(QStringLiteral("height")).toDouble() * m_aspect;
        const int r = row.value(QStringLiteral("index")).toInt();
        std::vector<int> indices;
        for (const QVariant &kv : row.value(QStringLiteral("keys")).toList()) {
            const QVariantMap m = kv.toMap();
            const QString kind = m.value(QStringLiteral("kind")).toString();
            const int i = m.value(QStringLiteral("index")).toInt();
            Key k;
            k.id = placeName(r, i);
            const qreal x = m.value(QStringLiteral("x")).toDouble(), w = m.value(QStringLiteral("w")).toDouble();
            k.rect = QRectF(x + kInset, y + kInset, qMax(0.1, w - 2 * kInset), qMax(0.1, h - 2 * kInset));
            k.label = m.value(QStringLiteral("label")).toString();
            k.dead = kind == QLatin1String("deadKey");
            k.modifier = kind == QLatin1String("function") || kind == QLatin1String("layer");
            k.absent = kind == QLatin1String("gap") || kind == QLatin1String("missing");
            // Top right: the hint, as phones show it. Top left: the gestures and a layer switch of a key that types.
            k.mark = m.value(QStringLiteral("hint")).toString();
            k.corner = (m.value(QStringLiteral("longPress")).toInt() > 0 ? QStringLiteral("…") : QString())
                       + (m.value(QStringLiteral("multiTap")).toInt() > 0 ? QStringLiteral("×") : QString())
                       + (m.value(QStringLiteral("flick")).toBool() ? QStringLiteral("↗") : QString())
                       + (!m.value(QStringLiteral("layerId")).toString().isEmpty() && kind != QLatin1String("layer")
                              ? QStringLiteral("→")
                              : QString());
            k.tip = describe(m, kind);
            indices.push_back(int(keys.size()));
            keys.push_back(std::move(k));
        }
        m_rows.push_back(std::move(indices));
    }
    const QString keep = selected();
    setKeys(std::move(keys));
    if (indexOf(keep) < 0)
        setSelected(QString());
}

bool TouchDeckView::placeOf(const QString &id, int *row, int *index) const
{
    const int k = indexOf(id);
    if (k < 0)
        return false;
    for (int r = 0; r < rowCount(); ++r)
        for (int i = 0; i < rowLength(r); ++i)
            if (m_rows[size_t(r)][size_t(i)] == k) {
                *row = r;
                *index = i;
                return true;
            }
    return false;
}

int TouchDeckView::selectedRow() const
{
    int r = -1, i = -1;
    return placeOf(selected(), &r, &i) ? r : -1;
}

int TouchDeckView::selectedIndex() const
{
    int r = -1, i = -1;
    return placeOf(selected(), &r, &i) ? i : -1;
}

void TouchDeckView::selectPlace(int row, int index)
{
    setSelected(row >= 0 && index >= 0 && index < rowLength(row) ? keys()[size_t(m_rows[size_t(row)][size_t(index)])].id
                                                                  : QString());
}

QString TouchDeckView::moveFrom(const QString &from, int dr, int dc) const
{
    const auto idAt = [this](int r, int i) { return keys()[size_t(m_rows[size_t(r)][size_t(i)])].id; };
    int row = -1, index = -1;
    if (!placeOf(from, &row, &index)) {
        for (int r = 0; r < rowCount(); ++r)
            if (rowLength(r) > 0)
                return idAt(r, 0);
        return {};
    }
    if (dc != 0)
        return idAt(row, qBound(0, index + dc, rowLength(row) - 1));
    int r = row + dr;
    while (r >= 0 && r < rowCount() && rowLength(r) == 0)
        r += dr;
    if (r < 0 || r >= rowCount())
        return {};
    const qreal x = keys()[size_t(m_rows[size_t(row)][size_t(index)])].rect.center().x();
    int best = 0;
    qreal bestD = 1e9;
    for (int i = 0; i < rowLength(r); ++i) {
        const qreal d = qAbs(keys()[size_t(m_rows[size_t(r)][size_t(i)])].rect.center().x() - x);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return idAt(r, best);
}

bool TouchDeckView::dropAt(const QPoint &pos, int *row, int *slot) const
{
    // The nearest row with keys (by its vertical centre), then the place before the first key right of pos.
    int bestRow = -1;
    qreal bestD = 1e9;
    for (int r = 0; r < rowCount(); ++r) {
        if (rowLength(r) == 0)
            continue;
        const QRect kr = keyRect(m_rows[size_t(r)].front());
        const qreal d = qAbs(kr.center().y() - pos.y());
        if (d < bestD) {
            bestD = d;
            bestRow = r;
        }
    }
    if (bestRow < 0)
        return false;
    int s = 0;
    while (s < rowLength(bestRow) && keyRect(m_rows[size_t(bestRow)][size_t(s)]).center().x() < pos.x())
        ++s;
    *row = bestRow;
    *slot = s;
    return true;
}

void TouchDeckView::mousePressEvent(QMouseEvent *event)
{
    KeyDeck::mousePressEvent(event);
    endDrag();
    if (event->button() == Qt::LeftButton) {
        m_pressIndex = keyAt(event->position().toPoint());
        m_pressPos = event->position().toPoint();
    }
}

void TouchDeckView::mouseMoveEvent(QMouseEvent *event)
{
    KeyDeck::mouseMoveEvent(event);
    if (m_pressIndex < 0)
        return;
    const QPoint pos = event->position().toPoint();
    if (!m_dragging && (pos - m_pressPos).manhattanLength() < QApplication::startDragDistance())
        return;
    if (!m_dragging) {
        m_dragging = true;
        setCursor(Qt::ClosedHandCursor);
    }
    int r = -1, s = -1;
    if (!dropAt(pos, &r, &s))
        r = s = -1;
    if (r != m_dropRow || s != m_dropSlot) {
        m_dropRow = r;
        m_dropSlot = s;
        update();
    }
}

void TouchDeckView::mouseReleaseEvent(QMouseEvent *event)
{
    const bool drop = m_dragging && m_dropRow >= 0;
    const int toRow = m_dropRow, slot = m_dropSlot;
    int row = -1, index = -1;
    const bool from = m_pressIndex >= 0 && placeOf(keys()[size_t(m_pressIndex)].id, &row, &index);
    endDrag();
    KeyDeck::mouseReleaseEvent(event);
    if (!drop || !from)
        return;
    // In its own row the key leaves its place first, so a drop right of it lands one place earlier.
    const int toIndex = toRow == row && slot > index ? slot - 1 : slot;
    if (toRow != row || toIndex != index)
        emit moveRequested(row, index, toRow, toIndex);
}

void TouchDeckView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && m_dragging) {
        endDrag();
        return;
    }
    KeyDeck::keyPressEvent(event);
}

void TouchDeckView::endDrag()
{
    if (m_dragging)
        unsetCursor();
    const bool shown = m_dropRow >= 0;
    m_pressIndex = -1;
    m_dragging = false;
    m_dropRow = m_dropSlot = -1;
    if (shown)
        update();
}

void TouchDeckView::paintEvent(QPaintEvent *event)
{
    KeyDeck::paintEvent(event);
    if (!m_dragging || m_dropRow < 0)
        return;
    // The drop place: a bar in the highlight colour between two keys (or at a row's end).
    const auto &row = m_rows[size_t(m_dropRow)];
    const QRect first = keyRect(row.front());
    const int x = m_dropSlot < int(row.size()) ? keyRect(row[size_t(m_dropSlot)]).left() - 2
                                               : keyRect(row.back()).right() + 2;
    QPainter p(this);
    p.fillRect(QRect(x - 1, first.top(), 3, first.height()), palette().color(QPalette::Highlight));
}

} // namespace kbl
