#include "keygeometry.h"

#include <QSet>

#include <algorithm>
#include <cmath>

namespace kbl {

namespace {

constexpr qreal kMainWidth = 15;  // the main block of a 104/105-key keyboard
constexpr qreal kClusterGap = 0.25; // between the main block, the navigation block and the number pad
constexpr qreal kRowGap = 0.5;      // below the function row, above the keys that have no place

QString s(const char *id)
{
    return QString::fromLatin1(id);
}

// F1-F12 (and F13-F24 above them): Escape, a gap of one key, three groups of four with half a key between them.
qreal functionKeyX(int n)
{
    return 2 + (n - 1) + 0.5 * ((n - 1) / 4);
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
    qreal y = 0;
    if (any(high)) {
        for (int i = 13; i <= 24; ++i)
            put(QStringLiteral("F%1").arg(i), functionKeyX(i - 12), y);
        y += 1;
    }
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
    // The number pad: tall + and Enter, wide 0. ABNT2 splits the + to make room for its NumpadComma.
    QStringList pad{s("NumLock"), s("NumpadDivide"), s("NumpadMultiply"), s("NumpadSubtract"), s("NumpadAdd"),
                    s("NumpadEnter"), s("NumpadDecimal")};
    for (int i = 0; i <= 9; ++i)
        pad << QStringLiteral("Numpad%1").arg(i);
    if (any(pad)) {
        const qreal px = nav ? navX + 3 + kClusterGap : navX;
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

    // Everything else the file has, in file order, below the keyboard.
    qreal width = 0;
    for (const PlacedKey &k : all)
        width = std::max(width, k.bounds().right());
    const int perRow = std::max(1, int(std::floor(width)));
    QStringList rest;
    for (const QString &id : known)
        if (!placed.contains(id))
            rest << id;
    for (int i = 0; i < rest.size(); ++i) {
        if (i == 0)
            bottom += kRowGap;
        put(rest[i], i % perRow, bottom + i / perRow);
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
