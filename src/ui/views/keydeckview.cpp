#include "keydeckview.h"

#include "kbldocument.h"

#include <QRegularExpression>

namespace kbl {

namespace {

constexpr qreal kInset = 0.05; // each side of a cap, in key units: 0.1u between keys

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

// The name an unbound key shows where the file gives it nothing to type (the keyboard's printed legend).
QString legend(const QString &id)
{
    static const QRegularExpression fn(QStringLiteral("^F[0-9]{1,2}$"));
    if (fn.match(id).hasMatch())
        return id;
    static const QHash<QString, const char *> names{
        {QStringLiteral("Escape"), QT_TRANSLATE_NOOP("KeyDeckView", "Esc")},
        {QStringLiteral("Backspace"), QT_TRANSLATE_NOOP("KeyDeckView", "Backspace")},
        {QStringLiteral("Tab"), QT_TRANSLATE_NOOP("KeyDeckView", "Tab")},
        {QStringLiteral("Enter"), QT_TRANSLATE_NOOP("KeyDeckView", "Enter")},
        {QStringLiteral("PrintScreen"), QT_TRANSLATE_NOOP("KeyDeckView", "PrtSc")},
        {QStringLiteral("ScrollLock"), QT_TRANSLATE_NOOP("KeyDeckView", "ScrLk")},
        {QStringLiteral("Pause"), QT_TRANSLATE_NOOP("KeyDeckView", "Pause")},
        {QStringLiteral("Insert"), QT_TRANSLATE_NOOP("KeyDeckView", "Ins")},
        {QStringLiteral("Home"), QT_TRANSLATE_NOOP("KeyDeckView", "Home")},
        {QStringLiteral("PageUp"), QT_TRANSLATE_NOOP("KeyDeckView", "PgUp")},
        {QStringLiteral("Delete"), QT_TRANSLATE_NOOP("KeyDeckView", "Del")},
        {QStringLiteral("End"), QT_TRANSLATE_NOOP("KeyDeckView", "End")},
        {QStringLiteral("PageDown"), QT_TRANSLATE_NOOP("KeyDeckView", "PgDn")},
        {QStringLiteral("ArrowUp"), QT_TRANSLATE_NOOP("KeyDeckView", "↑")},
        {QStringLiteral("ArrowLeft"), QT_TRANSLATE_NOOP("KeyDeckView", "←")},
        {QStringLiteral("ArrowDown"), QT_TRANSLATE_NOOP("KeyDeckView", "↓")},
        {QStringLiteral("ArrowRight"), QT_TRANSLATE_NOOP("KeyDeckView", "→")},
        {QStringLiteral("NumLock"), QT_TRANSLATE_NOOP("KeyDeckView", "Num")},
        {QStringLiteral("AudioVolumeMute"), QT_TRANSLATE_NOOP("KeyDeckView", "Mute")},
        {QStringLiteral("AudioVolumeDown"), QT_TRANSLATE_NOOP("KeyDeckView", "Vol −")},
        {QStringLiteral("AudioVolumeUp"), QT_TRANSLATE_NOOP("KeyDeckView", "Vol +")},
        {QStringLiteral("MediaTrackPrevious"), QT_TRANSLATE_NOOP("KeyDeckView", "Prev")},
        {QStringLiteral("MediaPlayPause"), QT_TRANSLATE_NOOP("KeyDeckView", "Play")},
        {QStringLiteral("MediaTrackNext"), QT_TRANSLATE_NOOP("KeyDeckView", "Next")},
        {QStringLiteral("MediaStop"), QT_TRANSLATE_NOOP("KeyDeckView", "Stop")},
        {QStringLiteral("BrowserBack"), QT_TRANSLATE_NOOP("KeyDeckView", "Back")},
        {QStringLiteral("BrowserForward"), QT_TRANSLATE_NOOP("KeyDeckView", "Fwd")},
        {QStringLiteral("BrowserRefresh"), QT_TRANSLATE_NOOP("KeyDeckView", "Rfsh")},
        {QStringLiteral("BrowserStop"), QT_TRANSLATE_NOOP("KeyDeckView", "Stop")},
        {QStringLiteral("BrowserSearch"), QT_TRANSLATE_NOOP("KeyDeckView", "Srch")},
        {QStringLiteral("BrowserFavorites"), QT_TRANSLATE_NOOP("KeyDeckView", "Favs")},
        {QStringLiteral("BrowserHome"), QT_TRANSLATE_NOOP("KeyDeckView", "Web")},
        {QStringLiteral("LaunchMail"), QT_TRANSLATE_NOOP("KeyDeckView", "Mail")},
        {QStringLiteral("LaunchApp1"), QT_TRANSLATE_NOOP("KeyDeckView", "App 1")},
        {QStringLiteral("LaunchApp2"), QT_TRANSLATE_NOOP("KeyDeckView", "App 2")},
        {QStringLiteral("Power"), QT_TRANSLATE_NOOP("KeyDeckView", "Power")},
        {QStringLiteral("Sleep"), QT_TRANSLATE_NOOP("KeyDeckView", "Sleep")},
        {QStringLiteral("WakeUp"), QT_TRANSLATE_NOOP("KeyDeckView", "Wake")},
        {QStringLiteral("Eject"), QT_TRANSLATE_NOOP("KeyDeckView", "Eject")},
        {QStringLiteral("SysRq"), QT_TRANSLATE_NOOP("KeyDeckView", "SysRq")},
        {QStringLiteral("Break"), QT_TRANSLATE_NOOP("KeyDeckView", "Break")},
    };
    const auto it = names.constFind(id);
    return it == names.constEnd() ? QString() : KeyDeckView::tr(it.value());
}

// A short form of a position name for the corner of a key too narrow for the whole name: the number pad's keys as
// "Num 7", "Num /"; the long names of the main block abbreviated; others as they are (cut with "…" when too long).
QString shortCorner(const QString &id)
{
    if (id.startsWith(QLatin1String("Numpad")) && id.size() > 6) {
        static const QHash<QString, QString> pad{
            {QStringLiteral("Divide"), QStringLiteral("/")},    {QStringLiteral("Multiply"), QStringLiteral("*")},
            {QStringLiteral("Subtract"), QStringLiteral("-")},  {QStringLiteral("Add"), QStringLiteral("+")},
            {QStringLiteral("Decimal"), QStringLiteral(".")},   {QStringLiteral("Comma"), QStringLiteral(",")},
            {QStringLiteral("Equal"), QStringLiteral("=")},     {QStringLiteral("Enter"), QStringLiteral("Ent")},
            {QStringLiteral("ParenLeft"), QStringLiteral("(")}, {QStringLiteral("ParenRight"), QStringLiteral(")")},
            {QStringLiteral("Backspace"), QStringLiteral("Bksp")}, {QStringLiteral("Hash"), QStringLiteral("#")},
            {QStringLiteral("Star"), QStringLiteral("*")},
        };
        const QString rest = id.mid(6);
        return KeyDeckView::tr("Num %1").arg(pad.value(rest, rest));
    }
    static const QHash<QString, const char *> names{
        {QStringLiteral("Backquote"), QT_TRANSLATE_NOOP("KeyDeckView", "Bkqt")},
        {QStringLiteral("BracketLeft"), QT_TRANSLATE_NOOP("KeyDeckView", "Brkt L")},
        {QStringLiteral("BracketRight"), QT_TRANSLATE_NOOP("KeyDeckView", "Brkt R")},
        {QStringLiteral("Backslash"), QT_TRANSLATE_NOOP("KeyDeckView", "Bksl")},
        {QStringLiteral("Semicolon"), QT_TRANSLATE_NOOP("KeyDeckView", "Semi")},
        {QStringLiteral("IntlBackslash"), QT_TRANSLATE_NOOP("KeyDeckView", "Intl \\")},
        {QStringLiteral("ContextMenu"), QT_TRANSLATE_NOOP("KeyDeckView", "Menu")},
        {QStringLiteral("NonConvert"), QT_TRANSLATE_NOOP("KeyDeckView", "NonCnv")},
        {QStringLiteral("KanaMode"), QT_TRANSLATE_NOOP("KeyDeckView", "Kana")},
    };
    const auto it = names.constFind(id);
    return it == names.constEnd() ? QString() : KeyDeckView::tr(it.value());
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

void KeyDeckView::setAllKeys(bool on)
{
    if (on == m_allKeys)
        return;
    m_allKeys = on;
    refresh();
}

void KeyDeckView::refresh()
{
    static const QRegularExpression prefix(QStringLiteral("^Key|^Digit"));
    std::vector<Key> keys;
    m_rows.clear();
    m_startRow = 0;
    const QVariantList rows = m_doc->keyboardRows(m_layer, m_allKeys);
    for (int r = 0; r < rows.size(); ++r) {
        std::vector<int> row;
        for (const QVariant &v : rows[r].toList()) {
            const QVariantMap m = v.toMap();
            Key k;
            k.id = m.value(QStringLiteral("id")).toString();
            // Cells touch on the 1u grid; the caps leave a gap between them.
            k.rect = m.value(QStringLiteral("rect")).toRectF().adjusted(kInset, kInset, -kInset, -kInset);
            if (m.contains(QStringLiteral("rect2")))
                k.rect2 = m.value(QStringLiteral("rect2")).toRectF().adjusted(kInset, kInset, -kInset, -kInset);
            if (k.id == QLatin1String("Escape"))
                m_startRow = r + 1; // the digit row
            const QString kind = m.value(QStringLiteral("kind")).toString();
            k.modifier = m.value(QStringLiteral("modifier")).toBool();
            k.dead = kind == QLatin1String("deadKey");
            k.absent = !m.value(QStringLiteral("present")).toBool();
            const QString fallback = m.value(QStringLiteral("fallback")).toString();
            const bool unbound = kind == QLatin1String("unbound");
            const QString shown = unbound && k.modifier                ? shortName(k.id)
                                  : unbound && fallback.isEmpty()      ? legend(k.id)
                                                                       : m.value(QStringLiteral("label")).toString();
            k.fallback = unbound && !fallback.isEmpty();
            k.label = k.fallback ? fallback : shown;
            // A key that shows its printed name needs no position name in the corner.
            k.name = unbound && !k.modifier && fallback.isEmpty() && !legend(k.id).isEmpty();
            k.corner = k.name ? QString() : QString(k.id).remove(prefix);
            k.cornerShort = k.corner.isEmpty() ? QString() : shortCorner(k.id);
            k.mark = kind == QLatin1String("nothing")     ? tr("none")
                     : kind == QLatin1String("key")       ? tr("key")
                     : kind == QLatin1String("codeUnits") ? tr("units")
                                                          : QString();
            k.tip = k.modifier       ? tr("%1: modifier key, held to choose a layer").arg(k.id)
                    : shown.isEmpty() ? k.id
                                      : k.id + QStringLiteral(" → ") + shown;
            row.push_back(int(keys.size()));
            keys.push_back(std::move(k));
        }
        m_rows.push_back(std::move(row));
    }
    setKeys(std::move(keys));
}

// Left and right: the neighbour in the row. Up and down: the first row in that direction with a key under this one
// (from the arrows up to End, from Delete down to the left arrow), else the nearest key of the next row.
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
        const auto &start = m_rows[size_t(qBound(0, m_startRow, int(m_rows.size()) - 1))];
        return start.empty() ? QString() : all[size_t(start.front())].id;
    }
    const auto &row = m_rows[size_t(atRow)];
    if (dc != 0)
        return all[size_t(row[size_t(qBound(0, atCol + dc, int(row.size()) - 1))])].id;
    const Key &at = all[size_t(index)];
    const qreal x = at.rect.center().x();
    for (int r = atRow + dr; r >= 0 && r < int(m_rows.size()); r += dr)
        for (int i : m_rows[size_t(r)]) {
            const Key &k = all[size_t(i)];
            if ((k.rect.left() <= x && x <= k.rect.right())
                || (!k.rect2.isEmpty() && k.rect2.left() <= x && x <= k.rect2.right()))
                return k.id;
        }
    const int r = atRow + dr;
    if (r < 0 || r >= int(m_rows.size()) || m_rows[size_t(r)].empty())
        return {};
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
