#include "keygeometry.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace kbl {

namespace {

constexpr qreal kMainWidth = 15;  // the main block of a 104/105-key keyboard
constexpr qreal kClusterGap = 0.25; // between the main block, the navigation block and the number pad
constexpr qreal kRowGap = 0.5;      // below the function row, above the keys that have no place
constexpr qreal kGroupGap = 0.5;    // between the groups of keys below the keyboard

QString s(const char *id)
{
    return QString::fromLatin1(id);
}

// F1-F12 (and F13-F24 above them): Escape, a gap of one key, three groups of four with half a key between them.
qreal functionKeyX(int n)
{
    return 2 + (n - 1) + 0.5 * ((n - 1) / 4);
}

// The number pad's extra keys: the four of the line above it first, in their places.
const QStringList kPadExtras{"NumpadEqual",       "NumpadParenLeft",      "NumpadParenRight",   "NumpadBackspace",
                             "NumpadComma",       "NumpadClear",          "NumpadClearEntry",   "NumpadHash",
                             "NumpadStar",        "NumpadMemoryStore",    "NumpadMemoryRecall", "NumpadMemoryClear",
                             "NumpadMemoryAdd",   "NumpadMemorySubtract"};

// The groups below the keyboard, in this order, each with its keys' order (W3C code names; names a group does not
// list follow its listed ones alphabetically).
enum Group { Media, Browser, Launch, System, International, NumberPad, Other, ScanCodes, kGroupCount };
const QStringList kGroupOrder[kGroupCount] = {
    {"MediaTrackPrevious", "MediaPlayPause", "MediaTrackNext", "MediaStop", "MediaPlay", "MediaPause", "MediaRecord",
     "MediaRewind", "MediaFastForward", "MediaSelect"},
    {"BrowserBack", "BrowserForward", "BrowserRefresh", "BrowserStop", "BrowserSearch", "BrowserFavorites",
     "BrowserHome"},
    {"LaunchMail", "LaunchApp1", "LaunchApp2"},
    {"Power", "Sleep", "WakeUp", "Eject", "SysRq", "Break", "Fn", "FnLock"},
    {"IntlBackslash", "IntlYen", "IntlRo", "NonConvert", "Convert", "KanaMode", "Lang1", "Lang2", "Lang3", "Lang4",
     "Lang5", "Hiragana", "Katakana"},
    kPadExtras,
    {},
    {},
};

qsizetype orderIn(const QStringList &order, const QString &id)
{
    const qsizetype i = order.indexOf(id);
    return i < 0 ? order.size() : i;
}

// A position named by its scan code ("sc5A", "scE021"): the code's value, else -1.
qint64 scanCodeValue(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^sc([0-9A-Fa-f]{1,8})$"));
    const QRegularExpressionMatch m = re.match(id);
    return m.hasMatch() ? m.captured(1).toLongLong(nullptr, 16) : -1;
}

int groupOf(const QString &id)
{
    for (int g = 0; g < kGroupCount; ++g)
        if (kGroupOrder[g].contains(id))
            return g;
    const auto starts = [&](const char *p) { return id.startsWith(QLatin1String(p)); };
    if (starts("Audio") || starts("Media"))
        return Media;
    if (starts("Browser"))
        return Browser;
    if (starts("Launch"))
        return Launch;
    if (starts("Intl") || starts("Lang"))
        return International;
    if (starts("Numpad"))
        return NumberPad;
    return scanCodeValue(id) >= 0 ? ScanCodes : Other;
}

bool before(int group, const QString &a, const QString &b)
{
    if (group == ScanCodes)
        return scanCodeValue(a) < scanCodeValue(b);
    const qsizetype ia = orderIn(kGroupOrder[group], a), ib = orderIn(kGroupOrder[group], b);
    return ia != ib ? ia < ib : a < b;
}

} // namespace

QList<QList<PlacedKey>> placeHardwareKeys(const QList<QStringList> &formRows, const QString &formId,
                                          const QStringList &known, bool everything)
{
    const QSet<QString> has(known.begin(), known.end());
    const auto shows = [&](const QString &id) { return everything || has.contains(id); };
    const auto any = [&](const QStringList &ids) {
        return everything || std::any_of(ids.begin(), ids.end(), [&](const QString &id) { return has.contains(id); });
    };
    QList<PlacedKey> all;
    QSet<QString> placed;
    const auto put = [&](const QString &id, qreal x, qreal y, qreal w = 1, qreal h = 1, QRectF rect2 = {}) {
        if (placed.contains(id))
            return;
        placed.insert(id);
        all << PlacedKey{id, QRectF(x, y, w, h), rect2};
    };
    const auto inForm = [&](const QString &id) {
        return std::any_of(formRows.begin(), formRows.end(), [&](const QStringList &r) { return r.contains(id); });
    };

    // F13-F24 directly above F1-F12, then the function row.
    QStringList high;
    for (int i = 13; i <= 24; ++i)
        high << QStringLiteral("F%1").arg(i);
    // The volume keys (Mute, Down, Up) share that row, above PrintScreen, ScrollLock and Pause, as on many full-size
    // keyboards; the row is there when either is.
    const QStringList volume{s("AudioVolumeMute"), s("AudioVolumeDown"), s("AudioVolumeUp")};
    const bool volumeKeys = any(volume);
    qreal y = 0;
    if (any(high))
        for (int i = 13; i <= 24; ++i)
            put(QStringLiteral("F%1").arg(i), functionKeyX(i - 12), y);
    if (any(high) || volumeKeys)
        y += 1;
    const qreal fnY = y;
    put(s("Escape"), 0, fnY);
    for (int i = 1; i <= 12; ++i)
        put(QStringLiteral("F%1").arg(i), functionKeyX(i), fnY);
    const qreal top = fnY + 1 + kRowGap;

    // The main block: form keys 1u wide; the frame keys and their widths come from the rows' shapes, so us, iso,
    // abnt2, jis, ks and a file's own forms alike end at 15u (a longer row makes the block wider).
    qreal mainWidth = kMainWidth;
    qreal qRowEnd = kMainWidth; // where the Q row's keys end: less than 15 - 1 leaves room for a two-row Enter
    const int last = int(formRows.size()) - 1;
    for (int r = 0; r <= last; ++r) {
        const qreal ry = top + r;
        const QStringList &row = formRows[r];
        qreal x = 0;
        const auto keys = [&](const QStringList &ids) {
            for (const QString &id : ids) {
                if (placed.contains(id))
                    continue;
                put(id, x, ry);
                x += 1;
            }
        };
        const auto fill = [&](const QString &id) { // a frame key that reaches the block's right edge
            put(id, x, ry, std::max<qreal>(1, kMainWidth - x));
            x += std::max<qreal>(1, kMainWidth - x);
        };
        if (r == last && r > 0 && row.contains(s("Space"))) {
            // Ctrl, Meta, Alt | the row (Space takes what is left) | AltGr, Meta, Menu, Ctrl, all 1.25u.
            QStringList middle;
            for (const QString &id : row) {
                if (id == QLatin1String("Space") && formId == QLatin1String("jis")) {
                    // JIS: the conversion keys beside a shorter space bar, where the file has them.
                    for (const char *j : {"NonConvert"})
                        if (shows(s(j)) && !inForm(s(j)))
                            middle << s(j);
                    middle << id;
                    for (const char *j : {"Convert", "KanaMode"})
                        if (shows(s(j)) && !inForm(s(j)))
                            middle << s(j);
                } else {
                    middle << id;
                }
            }
            for (const char *m : {"ControlLeft", "MetaLeft", "AltLeft"}) {
                put(s(m), x, ry, 1.25);
                x += 1.25;
            }
            const qreal right = kMainWidth - 4 * 1.25;
            const qreal space = std::max<qreal>(1, right - x - (middle.size() - 1));
            for (const QString &id : middle) {
                if (placed.contains(id))
                    continue;
                const qreal w = id == QLatin1String("Space") ? space : 1;
                put(id, x, ry, w);
                x += w;
            }
            x = std::max(x, right);
            for (const char *m : {"AltRight", "MetaRight", "ContextMenu", "ControlRight"}) {
                put(s(m), x, ry, 1.25);
                x += 1.25;
            }
        } else if (r == 0) {
            keys(row);
            fill(s("Backspace"));
        } else if (r == 1) {
            put(s("Tab"), 0, ry, 1.5);
            x = 1.5;
            keys(row);
            if (x > kMainWidth - 1 && x < kMainWidth && !all.isEmpty() && all.last().rect.top() == ry) {
                all.last().rect.setRight(kMainWidth); // ANSI: Backslash fills the row
                x = kMainWidth;
            }
            qRowEnd = x;
        } else if (r == 2) {
            put(s("CapsLock"), 0, ry, 1.75);
            x = 1.75;
            keys(row);
            const qreal w = std::max<qreal>(1, kMainWidth - x);
            if (qRowEnd <= kMainWidth - 1 && x < kMainWidth) {
                // A two-row Enter: ISO's (wider above) or the Korean big one (wider below). rect is the wider part,
                // rect2 the narrower one over both rows.
                const QRectF upper(qRowEnd, ry - 1, kMainWidth - qRowEnd, 1), lower(x, ry, w, 1);
                if (upper.width() >= lower.width())
                    put(s("Enter"), upper.x(), upper.y(), upper.width(), 1, QRectF(x, ry - 1, w, 2));
                else
                    put(s("Enter"), lower.x(), lower.y(), lower.width(), 1, QRectF(qRowEnd, ry - 1, upper.width(), 2));
            } else {
                put(s("Enter"), x, ry, w);
            }
            x += w;
        } else if (r == 3) {
            const qreal shift = row.value(0) == QLatin1String("IntlBackslash") ? 1.25 : 2.25;
            put(s("ShiftLeft"), 0, ry, shift);
            x = shift;
            keys(row);
            fill(s("ShiftRight"));
        } else {
            keys(row);
        }
        mainWidth = std::max(mainWidth, x);
    }
    // Frame keys of rows the form does not have (a short form): below it, at their usual widths.
    qreal y2 = top + formRows.size();
    {
        qreal x = 0;
        for (const char *f : {"Backspace", "Tab", "CapsLock", "Enter", "ShiftLeft", "ShiftRight", "ControlLeft",
                              "MetaLeft", "AltLeft", "AltRight", "MetaRight", "ContextMenu", "ControlRight"})
            if (!placed.contains(s(f))) {
                put(s(f), x, y2, 1.25);
                x += 1.25;
            }
        if (x > 0)
            y2 += 1;
    }
    qreal bottom = std::max(y2, top + 5);

    // The navigation block: PrintScreen, ScrollLock, Pause on the function row; Insert-PageUp and Delete-PageDown
    // beside the digit and Q rows; the inverted-T arrows beside the Shift and space rows.
    const qreal navX = mainWidth + kClusterGap;
    const bool nav = any({s("PrintScreen"), s("ScrollLock"), s("Pause"), s("Insert"), s("Home"), s("PageUp"),
                          s("Delete"), s("End"), s("PageDown"), s("ArrowUp"), s("ArrowLeft"), s("ArrowDown"),
                          s("ArrowRight")});
    if (nav) {
        put(s("PrintScreen"), navX, fnY);
        put(s("ScrollLock"), navX + 1, fnY);
        put(s("Pause"), navX + 2, fnY);
        put(s("Insert"), navX, top);
        put(s("Home"), navX + 1, top);
        put(s("PageUp"), navX + 2, top);
        put(s("Delete"), navX, top + 1);
        put(s("End"), navX + 1, top + 1);
        put(s("PageDown"), navX + 2, top + 1);
        put(s("ArrowUp"), navX + 1, top + 3);
        put(s("ArrowLeft"), navX, top + 4);
        put(s("ArrowDown"), navX + 1, top + 4);
        put(s("ArrowRight"), navX + 2, top + 4);
    }
    if (volumeKeys)
        for (int i = 0; i < 3; ++i)
            put(volume[i], navX + i, 0);
    // The number pad: tall + and Enter, wide 0. ABNT2 splits the + to make room for its NumpadComma.
    QStringList pad{s("NumLock"), s("NumpadDivide"), s("NumpadMultiply"), s("NumpadSubtract"), s("NumpadAdd"),
                    s("NumpadEnter"), s("NumpadDecimal")};
    for (int i = 0; i <= 9; ++i)
        pad << QStringLiteral("Numpad%1").arg(i);
    const qreal px = nav ? navX + 3 + kClusterGap : navX;
    if (any(pad)) {
        put(s("NumLock"), px, top);
        put(s("NumpadDivide"), px + 1, top);
        put(s("NumpadMultiply"), px + 2, top);
        put(s("NumpadSubtract"), px + 3, top);
        for (int i = 0; i < 9; ++i)
            put(QStringLiteral("Numpad%1").arg(i + 1), px + i % 3, top + 3 - i / 3);
        const bool split = formId == QLatin1String("abnt2") && shows(s("NumpadComma"));
        put(s("NumpadAdd"), px + 3, top + 1, 1, split ? 1 : 2);
        if (split)
            put(s("NumpadComma"), px + 3, top + 2);
        put(s("NumpadEnter"), px + 3, top + 3, 1, 2);
        put(s("Numpad0"), px, top + 4, 2);
        put(s("NumpadDecimal"), px + 2, top + 4);
    }

    // The number pad's extra keys on the line above it, which a 104/105-key keyboard leaves empty: =, (, ) and its
    // own Backspace in that order (Microsoft's Natural Ergonomic Keyboard 4000), others in the free places.
    QStringList padExtras;
    if (everything)
        padExtras << s("NumpadEqual");
    for (const QString &id : known)
        if (id.startsWith(QLatin1String("Numpad")) && !placed.contains(id) && !padExtras.contains(id))
            padExtras << id;
    std::stable_sort(padExtras.begin(), padExtras.end(), [](const QString &a, const QString &b) {
        return orderIn(kPadExtras, a) < orderIn(kPadExtras, b);
    });
    {
        QList<bool> used(4, false);
        QStringList free;
        for (const QString &id : padExtras) {
            const int slot = int(orderIn(kPadExtras, id));
            if (slot < 4 && !used[slot]) {
                used[slot] = true;
                put(id, px + slot, fnY);
            } else {
                free << id;
            }
        }
        for (int slot = 0; slot < 4 && !free.isEmpty(); ++slot)
            if (!used[slot])
                put(free.takeFirst(), px + slot, fnY);
    }

    // Everything else the file has, below the keyboard in groups (media, browser, launch, system, international,
    // number pad, other names, scan codes), half a key between groups, each in a fixed order.
    qreal width = 0;
    for (const PlacedKey &k : all)
        width = std::max(width, k.bounds().right());
    QList<QStringList> groups(kGroupCount);
    for (const QString &id : known)
        if (!placed.contains(id))
            groups[groupOf(id)] << id;
    qreal gx = 0, gy = bottom + kRowGap;
    for (int g = 0; g < kGroupCount; ++g) {
        QStringList &ids = groups[g];
        if (ids.isEmpty())
            continue;
        std::stable_sort(ids.begin(), ids.end(), [g](const QString &a, const QString &b) { return before(g, a, b); });
        if (gx > 0) {
            gx += kGroupGap;
            if (gx + ids.size() > width + 1e-9) { // a group that does not fit starts a new line
                gx = 0;
                gy += 1;
            }
        }
        for (const QString &id : ids) {
            if (gx > 0 && gx + 1 > width + 1e-9) {
                gx = 0;
                gy += 1;
            }
            put(id, gx, gy);
            gx += 1;
        }
    }

    // Rows by the top of each key, keys left to right: the reading and Tab order of assistive technology.
    std::stable_sort(all.begin(), all.end(), [](const PlacedKey &a, const PlacedKey &b) {
        const qreal ay = a.bounds().top(), by = b.bounds().top();
        return ay != by ? ay < by : a.bounds().left() < b.bounds().left();
    });
    QList<QList<PlacedKey>> rows;
    for (const PlacedKey &k : all) {
        if (rows.isEmpty() || rows.last().first().bounds().top() != k.bounds().top())
            rows.append(QList<PlacedKey>());
        rows.last() << k;
    }
    return rows;
}

} // namespace kbl
