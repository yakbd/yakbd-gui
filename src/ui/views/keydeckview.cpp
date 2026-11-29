#include "keydeckview.h"

#include "kbldocument.h"

#include <QRegularExpression>

namespace kbl {

namespace {

constexpr qreal kGap = 0.08;      // between keys and rows, in key units
constexpr qreal kFrameGap = 0.18; // extra space below the function row

QString shortName(const QString &id)
{
    static const QHash<QString, const char *> names{
        {QStringLiteral("ShiftLeft"), QT_TRANSLATE_NOOP("KeyDeckView", "Shift")},
        {QStringLiteral("ShiftRight"), QT_TRANSLATE_NOOP("KeyDeckView", "Shift")},
        {QStringLiteral("ControlLeft"), QT_TRANSLATE_NOOP("KeyDeckView", "Ctrl")},
        {QStringLiteral("ControlRight"), QT_TRANSLATE_NOOP("KeyDeckView", "Ctrl")},
        {QStringLiteral("AltLeft"), QT_TRANSLATE_NOOP("KeyDeckView", "Alt")},
        {QStringLiteral("AltRight"), QT_TRANSLATE_NOOP("KeyDeckView", "AltGr")},
        {QStringLiteral("MetaLeft"), QT_TRANSLATE_NOOP("KeyDeckView", "Meta")},
        {QStringLiteral("MetaRight"), QT_TRANSLATE_NOOP("KeyDeckView", "Meta")},
        {QStringLiteral("CapsLock"), QT_TRANSLATE_NOOP("KeyDeckView", "Caps")},
        {QStringLiteral("ContextMenu"), QT_TRANSLATE_NOOP("KeyDeckView", "Menu")},
    };
    const auto it = names.constFind(id);
    return it == names.constEnd() ? id : KeyDeckView::tr(it.value());
}

} // namespace

KeyDeckView::KeyDeckView(KblDocument *doc, QWidget *parent) : KeyDeck(parent), m_doc(doc)
{
    setAccessibleName(tr("Keyboard"));
    refresh();
}

void KeyDeckView::setLayer(int layer)
{
    if (layer == m_layer)
        return;
    m_layer = layer;
    refresh();
}

void KeyDeckView::refresh()
{
    static const QRegularExpression prefix(QStringLiteral("^Key|^Digit"));
    std::vector<Key> keys;
    m_rows.clear();
    const QVariantList rows = m_doc->keyboardRows(m_layer);
    qreal y = 0;
    for (int r = 0; r < rows.size(); ++r) {
        if (r == 1)
            y += kFrameGap;
        std::vector<int> row;
        qreal x = 0;
        for (const QVariant &v : rows[r].toList()) {
            const QVariantMap m = v.toMap();
            Key k;
            k.id = m.value(QStringLiteral("id")).toString();
            const qreal w = m.value(QStringLiteral("width")).toDouble();
            k.rect = QRectF(x, y, w > 0 ? w : 1, 1);
            x += k.rect.width() + kGap;
            const QString kind = m.value(QStringLiteral("kind")).toString();
            k.modifier = m.value(QStringLiteral("modifier")).toBool();
            k.dead = kind == QLatin1String("deadKey");
            k.absent = !m.value(QStringLiteral("present")).toBool();
            const QString shown = k.modifier && kind == QLatin1String("unbound") ? shortName(k.id)
                                                                                 : m.value(QStringLiteral("label")).toString();
            const QString fallback = m.value(QStringLiteral("fallback")).toString();
            k.fallback = kind == QLatin1String("unbound") && !fallback.isEmpty();
            k.label = k.fallback ? fallback : shown;
            k.corner = QString(k.id).remove(prefix);
            k.mark = kind == QLatin1String("nothing")     ? tr("none")
                     : kind == QLatin1String("key")       ? tr("key")
                     : kind == QLatin1String("codeUnits") ? tr("units")
                                                          : QString();
            k.tip = shown.isEmpty() ? k.id : k.id + QStringLiteral(" → ") + shown;
            row.push_back(int(keys.size()));
            keys.push_back(std::move(k));
        }
        m_rows.push_back(std::move(row));
        y += 1 + kGap;
    }
    setKeys(std::move(keys));
}

QString KeyDeckView::moveFrom(const QString &from, int dr, int dc) const
{
    if (m_rows.empty())
        return {};
    const auto &all = keys();
    int atRow = -1, atCol = -1;
    const int index = indexOf(from);
    for (int r = 0; r < int(m_rows.size()) && atRow < 0; ++r)
        for (int c = 0; c < int(m_rows[size_t(r)].size()); ++c)
            if (m_rows[size_t(r)][size_t(c)] == index) {
                atRow = r;
                atCol = c;
                break;
            }
    if (atRow < 0) {
        const auto &start = m_rows[size_t(qMin(1, int(m_rows.size()) - 1))];
        return start.empty() ? QString() : all[size_t(start.front())].id;
    }
    const auto &row = m_rows[size_t(atRow)];
    if (dc != 0)
        return all[size_t(row[size_t(qBound(0, atCol + dc, int(row.size()) - 1))])].id;
    const int r = qBound(0, atRow + dr, int(m_rows.size()) - 1);
    if (r == atRow || m_rows[size_t(r)].empty())
        return {};
    const qreal x = all[size_t(index)].rect.center().x();
    int best = m_rows[size_t(r)].front();
    qreal bestD = 1e9;
    for (int i : m_rows[size_t(r)]) {
        const qreal d = qAbs(all[size_t(i)].rect.center().x() - x);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return all[size_t(best)].id;
}

} // namespace kbl
