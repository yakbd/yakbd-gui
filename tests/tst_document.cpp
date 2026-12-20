// The editor's views and edits of a layout, without the CLI.
#include "kbldocument.h"
#include "keygeometry.h"
#include "reportmodel.h"
#include "schemamodel.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <functional>

using namespace kbl;

static QString data(const char *name)
{
    return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
}

// Every key of a keyboard picture by id: its cell and, for a two-row Enter, its second part.
static QHash<QString, QPair<QRectF, QRectF>> cells(const QVariantList &rows)
{
    QHash<QString, QPair<QRectF, QRectF>> out;
    for (const QVariant &r : rows)
        for (const QVariant &k : r.toList()) {
            const QVariantMap m = k.toMap();
            out.insert(m.value(QStringLiteral("id")).toString(),
                       {m.value(QStringLiteral("rect")).toRectF(), m.value(QStringLiteral("rect2")).toRectF()});
        }
    return out;
}

static QStringList ids(const QVariantList &row)
{
    QStringList out;
    for (const QVariant &k : row)
        out << k.toMap().value(QStringLiteral("id")).toString();
    return out;
}

class TestDocument : public QObject
{
    Q_OBJECT
private slots:
    void layersAndKeyboard()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("latin-altgr-deadkeys.kbl.json")));
        const QVariantList layers = doc.layers();
        QCOMPARE(layers.size(), 8);
        QCOMPARE(layers[0].toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Base"));
        QCOMPARE(layers[5].toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Shift+AltR"));

        const QVariantList rows = doc.keyboardRows(0);
        QVERIFY(rows.size() >= 5);
        bool sawQ = false;
        for (const QVariant &r : rows)
            for (const QVariant &k : r.toList()) {
                const QVariantMap m = k.toMap();
                if (m.value(QStringLiteral("id")) == QLatin1String("KeyQ")) {
                    sawQ = true;
                    QCOMPARE(m.value(QStringLiteral("label")).toString(), QStringLiteral("q"));
                    QCOMPARE(m.value(QStringLiteral("kind")).toString(), QStringLiteral("text"));
                }
            }
        QVERIFY(sawQ);
        // The form "us" puts Backslash at the end of the Q row (SPEC Appendix A); Tab is added in front.
        const QStringList qRow = ids(rows[2].toList());
        QCOMPARE(qRow.first(), QStringLiteral("Tab"));
        QVERIFY(qRow.contains(QStringLiteral("Backslash")));
    }

    // The keyboard picture (keygeometry.cpp): a 104/105-key keyboard on a 1u grid.
    void keyboardGeometryNoOverlaps()
    {
        // No two keys share any area, in every test layout, with and without the keys the layout does not use.
        for (const QString &name : QDir(qEnvironmentVariable("YAKBD_TESTDATA")).entryList({QStringLiteral("*.kbl.json")})) {
            KblDocument doc;
            QVERIFY(doc.open(data(name.toUtf8().constData())));
            for (bool all : {false, true}) {
                const auto c = cells(doc.keyboardRows(0, all));
                QVector<QPair<QString, QRectF>> parts;
                for (auto it = c.begin(); it != c.end(); ++it) {
                    parts.append({it.key(), it.value().first});
                    if (!it.value().second.isEmpty())
                        parts.append({it.key(), it.value().second});
                }
                for (int i = 0; i < parts.size(); ++i)
                    for (int j = i + 1; j < parts.size(); ++j) {
                        if (parts[i].first == parts[j].first)
                            continue;
                        const QRectF x = parts[i].second.intersected(parts[j].second);
                        QVERIFY2(x.width() < 1e-6 || x.height() < 1e-6,
                                 qPrintable(QStringLiteral("%1 (all %2): %3 overlaps %4").arg(name).arg(all)
                                                .arg(parts[i].first, parts[j].first)));
                    }
            }
        }
    }

    void keyboardGeometryRowsAndClusters()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("pinned-minimal-qwerty.kbl.json"))); // F13-F24, arrows, number pad; implied iso
        const QVariantList rows = doc.keyboardRows(0);
        const auto c = cells(rows);
        const auto r = [&](const char *id) { return c.value(QLatin1String(id)).first; };
        // F13-F24 directly above F1-F12, same columns; the function keys in groups of four.
        for (int i = 1; i <= 12; ++i) {
            const QRectF lo = r(qPrintable(QStringLiteral("F%1").arg(i))), hi = r(qPrintable(QStringLiteral("F%1").arg(i + 12)));
            QCOMPARE(hi.x(), lo.x());
            QCOMPARE(hi.bottom(), lo.top());
        }
        QCOMPARE(r("F1").x() - r("Escape").right(), 1.0);
        QCOMPARE(r("F5").x() - r("F4").right(), 0.5);
        QCOMPARE(r("F9").x() - r("F8").right(), 0.5);
        QCOMPARE(r("F12").right(), 15.0);
        QCOMPARE(ids(rows[0].toList()).first(), QStringLiteral("F13"));
        // ISO Enter: 1.5u on the Q row, 1.25u down into the A row, Backslash to its left.
        const auto enter = c.value(QStringLiteral("Enter"));
        QVERIFY(!enter.second.isEmpty());
        QCOMPARE(enter.first.top(), r("KeyQ").top());
        QCOMPARE(enter.first.width(), 1.5);
        QCOMPARE(enter.first.right(), 15.0);
        QCOMPARE(enter.second.width(), 1.25);
        QCOMPARE(enter.second.bottom(), r("KeyA").bottom());
        QCOMPARE(enter.second.left(), r("Backslash").right());
        QCOMPARE(r("IntlBackslash").right(), r("KeyZ").left());
        QCOMPARE(r("ShiftLeft").width(), 1.25);
        // Main block rows end at 15u.
        for (const char *last : {"Backspace", "ShiftRight", "ControlRight"})
            QCOMPARE(r(last).right(), 15.0);
        // Navigation block a quarter key right of the main block; inverted-T arrows beside Shift and Space.
        QCOMPARE(r("Insert").x(), 15.25);
        QCOMPARE(r("Insert").top(), r("Digit1").top());
        QCOMPARE(r("Delete").top(), r("KeyQ").top());
        QCOMPARE(r("ArrowUp").x(), r("ArrowDown").x());
        QCOMPARE(r("ArrowUp").bottom(), r("ArrowDown").top());
        QCOMPARE(r("ArrowUp").top(), r("KeyZ").top());
        QCOMPARE(r("ArrowDown").top(), r("Space").top());
        QCOMPARE(r("ArrowLeft").right(), r("ArrowDown").left());
        QCOMPARE(r("ArrowDown").right(), r("ArrowRight").left());
        // Number pad on the far right: tall + and Enter, wide 0.
        QCOMPARE(r("NumLock").x(), r("PageUp").right() + 0.25);
        QCOMPARE(r("NumLock").top(), r("Digit1").top());
        QCOMPARE(r("Numpad7").top(), r("KeyQ").top());
        QCOMPARE(r("Numpad1").top(), r("KeyZ").top());
        QCOMPARE(r("NumpadAdd").height(), 2.0);
        QCOMPARE(r("NumpadAdd").top(), r("Numpad9").top());
        QCOMPARE(r("NumpadEnter").height(), 2.0);
        QCOMPARE(r("NumpadEnter").bottom(), r("Space").bottom());
        QCOMPARE(r("Numpad0").width(), 2.0);
        QCOMPARE(r("NumpadDecimal").left(), r("Numpad0").right());

        // ANSI ("us"): Backslash 1.5u at the end of the Q row, a one-row Enter 2.25u, Shift 2.25u; a layout without
        // navigation keys or a number pad stays 15u wide.
        KblDocument us;
        QVERIFY(us.open(data("latin-altgr-deadkeys.kbl.json")));
        const auto u = cells(us.keyboardRows(0));
        QVERIFY(u.value(QStringLiteral("Enter")).second.isEmpty());
        QCOMPARE(u.value(QStringLiteral("Enter")).first, QRectF(12.75, u.value(QStringLiteral("KeyA")).first.top(), 2.25, 1));
        QCOMPARE(u.value(QStringLiteral("Backslash")).first.width(), 1.5);
        QCOMPARE(u.value(QStringLiteral("Backslash")).first.right(), 15.0);
        QCOMPARE(u.value(QStringLiteral("ShiftLeft")).first.width(), 2.25);
        qreal right = 0;
        for (const auto &k : u)
            right = qMax(right, k.first.right());
        QCOMPARE(right, 15.0);
        QVERIFY(!u.contains(QStringLiteral("F13")) && !u.contains(QStringLiteral("Numpad0")));
        // Show All Keys: F13-F24, the navigation block and the number pad, also where the file has none of them.
        const auto all = cells(us.keyboardRows(0, true));
        for (const char *id : {"F13", "F24", "Insert", "ArrowUp", "Numpad0", "NumpadEnter"})
            QVERIFY2(all.contains(QLatin1String(id)), id);
        QCOMPARE(all.value(QStringLiteral("F13")).first.x(), all.value(QStringLiteral("F1")).first.x());
    }

    // A position named only by its scan code shows when a layer binds it (or it is a modifier); one that only
    // declares its scan code (an import lists every code a DLL maps) shows with Show All Keys alone. Named keys
    // without bindings (F13, media keys) keep their homes as before.
    void keyboardHidesUnboundScanCodes()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("latin-altgr-deadkeys.kbl.json")));
        QVERIFY(doc.setJsonAt(QStringLiteral("/positions/sc5A"), QStringLiteral("{\"scanCode\": \"5A\"}")).isEmpty());
        QVERIFY(doc.setJsonAt(QStringLiteral("/positions/sc5B"), QStringLiteral("{\"scanCode\": \"5B\"}")).isEmpty());
        QVERIFY(doc.setJsonAt(QStringLiteral("/positions/F13"), QStringLiteral("{\"scanCode\": \"64\"}")).isEmpty());
        QVERIFY(doc.setJsonAt(QStringLiteral("/positions/MediaStop"), QStringLiteral("{\"scanCode\": \"E024\"}")).isEmpty());
        doc.setBinding(1, QStringLiteral("sc5B"), QStringLiteral("text"), QStringLiteral("x"));
        const auto shown = cells(doc.keyboardRows(0));
        QVERIFY(!shown.contains(QStringLiteral("sc5A")));
        QVERIFY(shown.contains(QStringLiteral("sc5B"))); // bound in another layer
        QVERIFY(shown.contains(QStringLiteral("F13")));
        QVERIFY(shown.contains(QStringLiteral("MediaStop")));
        const auto all = cells(doc.keyboardRows(0, true));
        QVERIFY(all.contains(QStringLiteral("sc5A")));
        QVERIFY(all.contains(QStringLiteral("sc5B")));
    }

    // The CLDR forms of SPEC Appendix A: every main row ends at 15u; JIS and ABNT2 keep their extra keys.
    void keyboardGeometryForms()
    {
        const QStringList digits{"Backquote", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7",
                                 "Digit8", "Digit9", "Digit0", "Minus", "Equal"};
        const QStringList q{"KeyQ", "KeyW", "KeyE", "KeyR", "KeyT", "KeyY", "KeyU", "KeyI", "KeyO", "KeyP", "BracketLeft", "BracketRight"};
        const QStringList a{"KeyA", "KeyS", "KeyD", "KeyF", "KeyG", "KeyH", "KeyJ", "KeyK", "KeyL", "Semicolon", "Quote"};
        const QStringList z{"KeyZ", "KeyX", "KeyC", "KeyV", "KeyB", "KeyN", "KeyM", "Comma", "Period", "Slash"};
        const QStringList space{"Space"};
        const QStringList bs{"Backslash"};
        const QHash<QString, QList<QStringList>> forms{
            {"us", {digits, q + bs, a, z, space}},
            {"iso", {digits, q, a + bs, QStringList{"IntlBackslash"} + z, space}},
            {"abnt2", {digits, q, a + bs, QStringList{"IntlBackslash"} + z + QStringList{"IntlRo"}, space}},
            {"jis", {digits + QStringList{"IntlYen"}, q, a + bs, z + QStringList{"IntlRo"}, space}},
            {"ks", {digits + bs, q, a, z, space}},
        };
        const QStringList known{"NonConvert", "Convert", "KanaMode", "NumpadComma", "Numpad1"};
        for (auto it = forms.begin(); it != forms.end(); ++it) {
            QHash<QString, PlacedKey> k;
            for (const auto &row : placeHardwareKeys(it.value(), it.key(), known))
                for (const PlacedKey &p : row)
                    k.insert(p.id, p);
            for (const char *last : {"Backspace", "Enter", "ShiftRight", "ControlRight"})
                QVERIFY2(qAbs(k.value(QLatin1String(last)).bounds().right() - 15) < 1e-9, qPrintable(it.key() + QLatin1Char(' ') + QLatin1String(last)));
            QCOMPARE(k.value(QStringLiteral("Tab")).rect.width(), 1.5);
            QCOMPARE(k.value(QStringLiteral("CapsLock")).rect.width(), 1.75);
            // Two-row Enter on iso, abnt2, jis (and the Korean big Enter); one row on us.
            QCOMPARE(k.value(QStringLiteral("Enter")).rect2.isEmpty(), it.key() == QLatin1String("us"));
            if (it.key() == QLatin1String("jis")) {
                QCOMPARE(k.value(QStringLiteral("IntlYen")).rect.right(), k.value(QStringLiteral("Backspace")).rect.left());
                QCOMPARE(k.value(QStringLiteral("NonConvert")).rect.right(), k.value(QStringLiteral("Space")).rect.left());
                QCOMPARE(k.value(QStringLiteral("Convert")).rect.left(), k.value(QStringLiteral("Space")).rect.right());
                QCOMPARE(k.value(QStringLiteral("KanaMode")).rect.left(), k.value(QStringLiteral("Convert")).rect.right());
            } else {
                QVERIFY(k.value(QStringLiteral("NonConvert")).rect.top() > k.value(QStringLiteral("Space")).rect.bottom());
            }
            // ABNT2 splits the number pad's + for its comma.
            QCOMPARE(k.value(QStringLiteral("NumpadAdd")).rect.height(), it.key() == QLatin1String("abnt2") ? 1.0 : 2.0);
        }
    }

    // Keys outside the 104/105-key set: the volume keys above PrintScreen-Pause, the number pad's extras on the line
    // above it, everything else below the keyboard in groups half a key apart, each in its fixed order.
    void keyboardGeometryHomes()
    {
        const QList<QStringList> us{
            {"Backquote", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9", "Digit0", "Minus", "Equal"},
            {"KeyQ", "KeyW", "KeyE", "KeyR", "KeyT", "KeyY", "KeyU", "KeyI", "KeyO", "KeyP", "BracketLeft", "BracketRight", "Backslash"},
            {"KeyA", "KeyS", "KeyD", "KeyF", "KeyG", "KeyH", "KeyJ", "KeyK", "KeyL", "Semicolon", "Quote"},
            {"KeyZ", "KeyX", "KeyC", "KeyV", "KeyB", "KeyN", "KeyM", "Comma", "Period", "Slash"},
            {"Space"}};
        const auto place = [&](const QStringList &known, bool everything = false) {
            QHash<QString, QRectF> k;
            QStringList order;
            for (const auto &row : placeHardwareKeys(us, QStringLiteral("us"), known, everything))
                for (const PlacedKey &p : row) {
                    k.insert(p.id, p.bounds());
                    order << p.id;
                }
            return qMakePair(k, order);
        };
        const QStringList below{"scE021", "MediaStop", "Sleep", "sc7C", "BrowserHome", "IntlRo", "Foo", "SysRq",
                                "LaunchMail", "MediaPlayPause", "NonConvert", "BrowserBack", "sc5A"};
        const auto [k, order] = place(QStringList{"F13", "PrintScreen", "Numpad1", "AudioVolumeUp", "NumpadComma",
                                                  "NumpadParenLeft", "NumpadEqual"} + below);
        // Mute, Down, Up above PrintScreen, ScrollLock, Pause, in the row of F13-F24.
        int i = 0;
        for (const char *v : {"AudioVolumeMute", "AudioVolumeDown", "AudioVolumeUp"}) {
            const QRectF under = k.value(QStringList{"PrintScreen", "ScrollLock", "Pause"}[i++]);
            QCOMPARE(k.value(QLatin1String(v)).x(), under.x());
            QCOMPARE(k.value(QLatin1String(v)).bottom(), under.top());
            QCOMPARE(k.value(QLatin1String(v)).top(), k.value(QStringLiteral("F13")).top());
        }
        // = and ( in their places over the number pad's first columns, the comma in the next free one.
        const QRectF numLock = k.value(QStringLiteral("NumLock"));
        QCOMPARE(k.value(QStringLiteral("NumpadEqual")).x(), numLock.x());
        QCOMPARE(k.value(QStringLiteral("NumpadParenLeft")).x(), numLock.x() + 1);
        QCOMPARE(k.value(QStringLiteral("NumpadComma")).x(), numLock.x() + 2);
        QCOMPARE(k.value(QStringLiteral("NumpadEqual")).top(), k.value(QStringLiteral("F1")).top());
        // Below: media, browser, launch, system, international, other names, scan codes (by value).
        const QStringList expected{"MediaPlayPause", "MediaStop", "BrowserBack", "BrowserHome", "LaunchMail", "Sleep",
                                   "SysRq", "IntlRo", "NonConvert", "Foo", "sc5A", "sc7C", "scE021"};
        QCOMPARE(order.mid(order.size() - expected.size()), expected);
        QVERIFY(k.value(QStringLiteral("MediaPlayPause")).top() >= k.value(QStringLiteral("Space")).bottom() + 0.5);
        QCOMPARE(k.value(QStringLiteral("MediaPlayPause")).x(), 0.0);
        for (int j = 1; j < expected.size(); ++j) {
            const QRectF a = k.value(expected[j - 1]), b = k.value(expected[j]);
            if (a.top() != b.top())
                continue; // a new line
            const bool sameGroup = QSet<QString>{"MediaStop", "BrowserHome", "SysRq", "NonConvert", "sc7C", "scE021"}
                                       .contains(expected[j]);
            QCOMPARE(b.left() - a.right(), sameGroup ? 0.0 : 0.5);
        }

        // No F13-F24 and no navigation block: the volume keys still get a row above the function row.
        const auto [v, vOrder] = place({"AudioVolumeMute"});
        QCOMPARE(v.value(QStringLiteral("AudioVolumeMute")).top(), 0.0);
        QCOMPARE(v.value(QStringLiteral("AudioVolumeUp")).top(), 0.0);
        QCOMPARE(v.value(QStringLiteral("Escape")).top(), 1.0);
        QCOMPARE(v.value(QStringLiteral("AudioVolumeMute")).x(), 15.25);
        QVERIFY(!v.contains(QStringLiteral("PrintScreen")) && !v.contains(QStringLiteral("F13")));
        // Show All Keys: the volume keys and = have a home, so they show too; the groups below stay the file's.
        const auto [e, eOrder] = place({}, true);
        QCOMPARE(e.value(QStringLiteral("AudioVolumeMute")).x(), e.value(QStringLiteral("PrintScreen")).x());
        QCOMPARE(e.value(QStringLiteral("NumpadEqual")).x(), e.value(QStringLiteral("NumLock")).x());
        QVERIFY(!e.contains(QStringLiteral("MediaStop")));
    }

    void bindingsAndFallback()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        // Layer 2 is Caps Lock; digits are not bound there, so they come from the base layer (SPEC §9.3).
        const QVariantMap digit = doc.bindingAt(2, QStringLiteral("Digit1"));
        QCOMPARE(digit.value(QStringLiteral("kind")).toString(), QStringLiteral("unbound"));
        QCOMPARE(digit.value(QStringLiteral("fallback")).toString(), QStringLiteral("1"));
        QCOMPARE(doc.bindingAt(0, QStringLiteral("Backspace")).value(QStringLiteral("kind")).toString(), QStringLiteral("action"));
        QCOMPARE(doc.bindingAt(0, QStringLiteral("Escape")).value(QStringLiteral("display")).toString(), QStringLiteral("Esc"));

        doc.setBinding(0, QStringLiteral("KeyQ"), QStringLiteral("nothing"), {});
        QCOMPARE(doc.bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("kind")).toString(), QStringLiteral("nothing"));
        doc.setBinding(0, QStringLiteral("KeyQ"), QStringLiteral("unbound"), {});
        QVERIFY(!doc.exists(QStringLiteral("/hardware/layers/0/bindings/KeyQ")));
        doc.undo();
        doc.undo();
        QCOMPARE(doc.bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString(), QStringLiteral("q"));
        QVERIFY(!doc.dirty());
    }

    void deadKeys()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("latin-altgr-deadkeys.kbl.json")));
        QVERIFY(doc.deadKeyIds().contains(QStringLiteral("acute")));
        const QVariantList entries = doc.deadKeyEntries(QStringLiteral("acute"));
        QVERIFY(!entries.isEmpty());
        const int n = entries.size();
        doc.addDeadKeyEntry(QStringLiteral("acute"), QStringLiteral("w"), QStringLiteral("ẃ"));
        QCOMPARE(doc.deadKeyEntries(QStringLiteral("acute")).size(), n + 1);
        doc.setDeadKeyEntry(QStringLiteral("acute"), n, QStringLiteral("W"), QStringLiteral("Ẃ"));
        QCOMPARE(doc.deadKeyEntries(QStringLiteral("acute")).last().toMap().value(QStringLiteral("result")).toString(),
                 QStringLiteral("Ẃ"));
        doc.removeDeadKeyEntry(QStringLiteral("acute"), n);
        QCOMPARE(doc.deadKeyEntries(QStringLiteral("acute")).size(), n);

        QVERIFY(!doc.addDeadKey(QStringLiteral("acute"), QStringLiteral("x")).isEmpty()); // exists
        QVERIFY(!doc.addDeadKey(QStringLiteral("a b"), QStringLiteral("x")).isEmpty());   // not an id
        QVERIFY(doc.addDeadKey(QStringLiteral("ring"), QStringLiteral("˚")).isEmpty());
        doc.setBinding(5, QStringLiteral("KeyR"), QStringLiteral("deadKey"), QStringLiteral("ring"));
        QCOMPARE(doc.bindingAt(5, QStringLiteral("KeyR")).value(QStringLiteral("kind")).toString(), QStringLiteral("deadKey"));
        QCOMPARE(doc.bindingAt(5, QStringLiteral("KeyR")).value(QStringLiteral("display")).toString(), QStringLiteral("˚"));
    }

    void mergePinnedValues()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        const QByteArray before = doc.bytes();
        QFile f(data("pinned-minimal-qwerty.kbl.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        JPtr pinned = parseValue(f.readAll(), nullptr);
        QVERIFY(pinned);
        const int n = doc.mergeMissing(pinned, QStringLiteral("Pin defaults"));
        QVERIFY(n > 0);
        QVERIFY(doc.exists(QStringLiteral("/targets/windows/dllName")));
        QCOMPARE(doc.valueAt(QStringLiteral("/targets/windows/registration/langId")).toString(), QStringLiteral("0409"));
        // Every line that was there is still there: the only removed lines are ones that gained a comma.
        const QList<QByteArray> oldLines = before.split('\n');
        const QList<QByteArray> newLines = doc.bytes().split('\n');
        int j = 0;
        for (const QByteArray &l : oldLines) {
            while (j < newLines.size() && newLines[j] != l && newLines[j] != l + ',')
                ++j;
            QVERIFY2(j < newLines.size(), l.constData());
            ++j;
        }
        QCOMPARE(doc.undoText(), QStringLiteral("Pin defaults"));
        doc.undo();
        QCOMPARE(doc.bytes(), before);
        QCOMPARE(doc.mergeMissing(parseValue(doc.bytes(), nullptr), QStringLiteral("x")), 0);
    }

    void jsonEditing()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        QVERIFY(!doc.setJsonAt(QStringLiteral("/settings"), QStringLiteral("{\"capsLockFallback\": ")).isEmpty());
        QVERIFY(doc.setJsonAt(QStringLiteral("/settings"), QStringLiteral("{\"capsLockFallback\": false}")).isEmpty());
        QCOMPARE(doc.valueAt(QStringLiteral("/settings/capsLockFallback")).toBool(), false);
        QVERIFY(doc.bindingAt(2, QStringLiteral("Digit1")).value(QStringLiteral("fallback")).toString().isEmpty());
    }

    void newDocument()
    {
        KblDocument doc;
        doc.newDocument();
        QVERIFY(doc.loaded());
        QVERIFY(doc.dirty());
        QVERIFY(doc.filePath().isEmpty());
        QCOMPARE(doc.valueAt(QStringLiteral("/kbl")).toString(), QStringLiteral("0.13")); // new files: the latest format
        QCOMPARE(doc.valueAt(QStringLiteral("/$schema")).toString(), SchemaModel::schemaIdOf(QStringLiteral("0.13")));
        // The core only: no output is added, and no position carries an output's data.
        QVERIFY(!doc.exists(QStringLiteral("/targets")));
        QVERIFY(doc.addedTargets().isEmpty());
        for (const QString &p : doc.keysAt(QStringLiteral("/positions")))
            QCOMPARE(doc.keysAt(QStringLiteral("/positions/") + p), QStringList{QStringLiteral("scanCode")});
    }

    // Adding an output writes {} (and `targets` when absent), removing deletes it (and an emptied `targets`); each is
    // one undo step. A value inside an output the file does not add is not written.
    void addAndRemoveTargets()
    {
        SchemaModel schema;
        KblDocument doc;
        doc.setSchema(&schema);
        doc.newDocument();
        const QByteArray fresh = doc.bytes();
        doc.setValueAt(QStringLiteral("/targets/macos/layoutName"), QStringLiteral("Demo"));
        QCOMPARE(doc.bytes(), fresh);
        QVERIFY(!doc.canUndo());
        QVERIFY(doc.addTarget(QStringLiteral("macos"), QStringLiteral("Add macOS")));
        QCOMPARE(doc.undoText(), QStringLiteral("Add macOS"));
        QCOMPARE(doc.addedTargets(), QStringList{QStringLiteral("macos")});
        QCOMPARE(doc.jsonAt(QStringLiteral("/targets/macos")), QStringLiteral("{}"));
        QVERIFY(!doc.addTarget(QStringLiteral("macos"))); // added already
        QVERIFY(doc.addTarget(QStringLiteral("dof")));
        QCOMPARE(doc.addedTargets(), (QStringList{QStringLiteral("macos"), QStringLiteral("dof")}));
        QVERIFY(doc.removeTarget(QStringLiteral("macos")));
        QCOMPARE(doc.addedTargets(), QStringList{QStringLiteral("dof")});
        QVERIFY(doc.removeTarget(QStringLiteral("dof")));
        QVERIFY(!doc.exists(QStringLiteral("/targets"))); // the last output takes `targets` with it
        QCOMPARE(doc.bytes(), fresh);
        QVERIFY(!doc.removeTarget(QStringLiteral("dof")));
        doc.undo();
        doc.undo();
        QCOMPARE(doc.addedTargets(), (QStringList{QStringLiteral("macos"), QStringLiteral("dof")}));
        doc.redo();
        QCOMPARE(doc.addedTargets(), QStringList{QStringLiteral("dof")});
        while (doc.canUndo())
            doc.undo();
        QCOMPARE(doc.bytes(), fresh);
    }

    // Clearing the last field of an added output keeps it added ({}: its default rules); Fix offers no removal of it.
    // A nested object still goes with its last member.
    void emptiedTargetStays()
    {
        SchemaModel schema;
        KblDocument doc;
        doc.setSchema(&schema);
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        QVERIFY(doc.addTarget(QStringLiteral("macos")));
        doc.setValueAt(QStringLiteral("/targets/macos/layoutName"), QStringLiteral("Demo"));
        QCOMPARE(doc.valueAt(QStringLiteral("/targets/macos/layoutName")).toString(), QStringLiteral("Demo"));
        doc.removeAt(QStringLiteral("/targets/macos/layoutName"));
        QVERIFY(doc.exists(QStringLiteral("/targets/macos")));
        QCOMPARE(doc.jsonAt(QStringLiteral("/targets/macos")), QStringLiteral("{}"));
        QVERIFY(doc.fixFor(QStringLiteral("/targets/macos")).isEmpty());
        QVERIFY(!doc.applyFix(QStringLiteral("/targets/macos")));
        // windows.registration holds only langId: clearing it removes registration, and windows stays.
        doc.removeAt(QStringLiteral("/targets/windows/registration/langId"));
        QVERIFY(!doc.exists(QStringLiteral("/targets/windows/registration")));
        QVERIFY(doc.exists(QStringLiteral("/targets/windows")));
        // A pin never adds an output: only members of the added ones come in.
        ParseError e;
        JPtr pinned = parseValue(R"({"targets": {"kanata": {"layers": []}, "macos": {"layoutName": "Pinned"}}})", &e);
        QCOMPARE(doc.mergeMissing(pinned, QStringLiteral("Pin")), 1);
        QVERIFY(!doc.exists(QStringLiteral("/targets/kanata")));
        QCOMPARE(doc.valueAt(QStringLiteral("/targets/macos/layoutName")).toString(), QStringLiteral("Pinned"));
    }

    // The latest bundled schema, format 0.13, with the form of every output (keyd is new in 0.13).
    void bundledSchema()
    {
        SchemaModel s;
        QCOMPARE(s.schemaId(), QStringLiteral("https://yakbd.github.io/kbl-spec/schema/0.13/kbl.schema.json"));
        for (const char *p : {"/metadata", "/settings", "/hostLayout", "/targets/windows", "/targets/klc", "/targets/cldr",
                              "/targets/macos", "/targets/xkb", "/targets/android", "/targets/androidime", "/targets/ios",
                              "/targets/chromeos", "/targets/keyman", "/targets/qmk", "/targets/via", "/targets/vial",
                              "/targets/kanata", "/targets/dof", "/targets/akl", "/targets/kbdgen", "/targets/keyd"})
            QVERIFY2(!s.fields(s.schemaFor(QLatin1String(p))).isEmpty(), p);
        QVERIFY(!s.describe(QStringLiteral("/targets/macos/layoutName")).isEmpty());
        // The keyd form: the members of targets.keyd, in the schema's order.
        QStringList keyd;
        for (const QVariant &v : s.fields(s.schemaFor(QStringLiteral("/targets/keyd"))))
            keyd << v.toMap().value(QStringLiteral("name")).toString();
        QCOMPARE(keyd, (QStringList{QStringLiteral("ids"), QStringLiteral("name"), QStringLiteral("keys"), QStringLiteral("capsLock"),
                                    QStringLiteral("deadKeys"), QStringLiteral("onLoss")}));
        QVERIFY(!s.schemaFor(QStringLiteral("/touch/0/orientation")).isEmpty());
        // Every object field of every form has fields and a description (the pointers run through the $defs).
        int objects = 0;
        std::function<void(const QString &, int)> walk = [&](const QString &ptr, int depth) {
            for (const QVariant &v : s.fields(ptr)) {
                const QVariantMap f = v.toMap();
                QVERIFY2(!f.value(QStringLiteral("description")).toString().isEmpty(), qPrintable(f.value(QStringLiteral("schema")).toString()));
                if (f.value(QStringLiteral("kind")) == QLatin1String("object") && depth < 6) {
                    ++objects;
                    QVERIFY2(!s.fields(f.value(QStringLiteral("schema")).toString()).isEmpty(), qPrintable(f.value(QStringLiteral("schema")).toString()));
                    walk(f.value(QStringLiteral("schema")).toString(), depth + 1);
                }
            }
        };
        walk(s.schemaFor(QStringLiteral("/targets")), 0);
        walk(s.schemaFor(QStringLiteral("/metadata")), 0);
        walk(s.schemaFor(QStringLiteral("/settings")), 0);
        QVERIFY(objects > 10);
        for (const QString &version : SchemaModel::versions()) {
            QFile f(QStringLiteral(":/yakbd/schema/%1/kbl.schema.json").arg(version));
            QVERIFY(f.open(QIODevice::ReadOnly));
            ParseError e;
            JPtr root = parseValue(f.readAll(), &e);
            QVERIFY(root);
            QCOMPARE(resolve(root, QStringLiteral("/properties/kbl/const"))->str, version);
        }
        // The 0.12 forms have no keyd.
        s.setVersion(QStringLiteral("0.12"));
        QVERIFY(s.schemaFor(QStringLiteral("/targets/keyd")).isEmpty() || s.fields(s.schemaFor(QStringLiteral("/targets/keyd"))).isEmpty());
        QVERIFY(!s.fields(s.schemaFor(QStringLiteral("/targets/kanata"))).isEmpty());
    }

    // The bundled known values (a copy of the spec's schema/0.13/kbl.known-values.json, the latest): every field it
    // names is in the bundled schema, every value is one that field accepts, and the forms get them through the $refs.
    void bundledKnownValues()
    {
        SchemaModel s;
        QCOMPARE(s.canonical(s.schemaFor(QStringLiteral("/targets/windows/registration/langId"))),
                 QStringLiteral("#/$defs/WindowsRegistration/properties/langId"));
        QCOMPARE(s.canonical(s.schemaFor(QStringLiteral("/targets/windows/keyboardType/type"))),
                 QStringLiteral("#/$defs/TargetsWindows/properties/keyboardType/properties/type"));
        QCOMPARE(s.canonical(s.schemaFor(QStringLiteral("/targets/windows"))), QStringLiteral("#/$defs/TargetsWindows"));
        QFile kf(QStringLiteral(":/yakbd/schema/0.13/kbl.known-values.json"));
        QVERIFY(kf.open(QIODevice::ReadOnly));
        const QJsonObject known = QJsonDocument::fromJson(kf.readAll()).object();
        QCOMPARE(known.value(QStringLiteral("specVersion")).toString(), QStringLiteral("0.13"));
        QFile sf(QStringLiteral(":/yakbd/schema/0.13/kbl.schema.json"));
        QVERIFY(sf.open(QIODevice::ReadOnly));
        ParseError e;
        JPtr root = parseValue(sf.readAll(), &e);
        QVERIFY(root);
        const QJsonObject fields = known.value(QStringLiteral("fields")).toObject();
        QVERIFY(!fields.isEmpty());
        QCOMPARE(s.knownValueFields().size(), fields.size());
        for (auto it = fields.begin(); it != fields.end(); ++it) {
            QVERIFY2(it.key().startsWith(QLatin1Char('#')), qPrintable(it.key()));
            JPtr node = resolve(root, it.key().mid(1));
            QVERIFY2(node, qPrintable(it.key()));
            const QJsonArray values = known.value(QStringLiteral("lists")).toObject().value(it.value().toString())
                                          .toObject().value(QStringLiteral("values")).toArray();
            QVERIFY2(!values.isEmpty(), qPrintable(it.value().toString()));
            JPtr type = node->member(QStringLiteral("type")), pattern = node->member(QStringLiteral("pattern"));
            const QRegularExpression re(pattern ? pattern->str : QStringLiteral(".*"));
            for (const QJsonValue &v : values) {
                const QJsonValue value = v.toObject().value(QStringLiteral("value"));
                QVERIFY2(!v.toObject().value(QStringLiteral("label")).toString().isEmpty(), qPrintable(it.key()));
                if (type && type->str == QLatin1String("integer")) {
                    QVERIFY2(value.isDouble(), qPrintable(it.key()));
                } else {
                    QVERIFY2(value.isString(), qPrintable(it.key()));
                    QVERIFY2(re.match(value.toString()).hasMatch(), qPrintable(it.key() + QLatin1Char(' ') + value.toString()));
                }
            }
        }
        // langId gets its list in the Windows form (the property sits in a $defs entry the form reaches by $ref).
        auto fieldNamed = [](const QVariantList &list, const char *name) {
            for (const QVariant &v : list)
                if (v.toMap().value(QStringLiteral("name")) == QLatin1String(name))
                    return v.toMap();
            return QVariantMap();
        };
        if (fields.contains(QStringLiteral("#/$defs/WindowsRegistration/properties/langId")))
            QVERIFY(!fieldNamed(s.fields(s.schemaFor(QStringLiteral("/targets/windows/registration"))), "langId")
                         .value(QStringLiteral("knownValues")).toList().isEmpty());

        // Another file (the tests' own made-up values): the lists, the value as text (an integer too), the labels.
        QFile tf(data("known-values-test.json"));
        QVERIFY(tf.open(QIODevice::ReadOnly));
        QVERIFY(s.loadKnownValues(tf.readAll()));
        QVERIFY(!s.loadKnownValues("[]"));
        const QVariantList langs = fieldNamed(s.fields(s.schemaFor(QStringLiteral("/targets/windows/registration"))), "langId")
                                       .value(QStringLiteral("knownValues")).toList();
        QCOMPARE(langs.size(), 3);
        QCOMPARE(langs[1].toMap().value(QStringLiteral("value")).toString(), QStringLiteral("0A02"));
        QCOMPARE(langs[1].toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Second test language"));
        const QVariantList types = fieldNamed(s.fields(s.schemaFor(QStringLiteral("/targets/windows/keyboardType"))), "type")
                                       .value(QStringLiteral("knownValues")).toList();
        QCOMPARE(types.size(), 2);
        QCOMPARE(types[1].toMap().value(QStringLiteral("value")).toString(), QStringLiteral("9"));
        QVERIFY(!fieldNamed(s.fields(s.schemaFor(QStringLiteral("/targets/windows/registration"))), "klid")
                     .contains(QStringLiteral("knownValues")));
    }

    // Edits never change `kbl` or `$schema` (an output of a later format aside, keydRaisesTheVersion): adding and
    // removing outputs, their fields, loss kinds, touch members.
    void editsKeepTheVersion()
    {
        QFile f(data("minimal-qwerty.kbl.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll();
        QVERIFY(bytes.contains("\"kbl\": \"0.12\""));
        KblDocument doc;
        QVERIFY(doc.loadBytes(bytes, QStringLiteral("x.kbl.json"), true));
        QCOMPARE(doc.bytes(), bytes);
        const QString schema = doc.valueAt(QStringLiteral("/$schema")).toString();
        const std::vector<std::function<void()>> edits{
            [&] { doc.addTarget(QStringLiteral("macos")); },
            [&] { doc.setValueAt(QStringLiteral("/targets/macos/layoutName"), QStringLiteral("Demo"), QStringLiteral("Set layoutName")); },
            [&] { doc.addTarget(QStringLiteral("ios")); },
            [&] { doc.setJsonAt(QStringLiteral("/onLoss"), QStringLiteral(R"({"kinds": {"general.deviceClassDerived": "error"}})")); },
            [&] { doc.setJsonAt(QStringLiteral("/touch"), QStringLiteral(R"([{"layers": [{"id": "base", "rows": [["a"]]}]}])")); },
            [&] { doc.setValueAt(QStringLiteral("/touch/0/orientation"), QStringLiteral("portrait")); },
            [&] { doc.setJsonAt(QStringLiteral("/touch/0/layers/0/rowHeights"), QStringLiteral("[1]")); },
            [&] { doc.removeTarget(QStringLiteral("ios")); },
            [&] { doc.removeTarget(QStringLiteral("macos")); },
            [&] { doc.removeAt(QStringLiteral("/touch")); },
        };
        for (const auto &edit : edits) {
            edit();
            QCOMPARE(doc.formatVersion(), QStringLiteral("0.12"));
            QCOMPARE(doc.valueAt(QStringLiteral("/$schema")).toString(), schema);
        }
        while (doc.canUndo())
            doc.undo();
        QCOMPARE(doc.bytes(), bytes);
    }

    // keyd is new in 0.13: adding it to a 0.12 file sets `kbl` and `$schema` to 0.13 in the same undo step, and only
    // them; a 0.13 file keeps its version, and a file without `$schema` gets none.
    void keydRaisesTheVersion()
    {
        SchemaModel schema;
        QFile f(data("minimal-qwerty.kbl.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll();
        KblDocument doc;
        doc.setSchema(&schema);
        QVERIFY(doc.loadBytes(bytes, QStringLiteral("x.kbl.json"), true));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.12"));
        QVERIFY(doc.addTarget(QStringLiteral("keyd"), QStringLiteral("Add keyd")));
        QCOMPARE(doc.undoText(), QStringLiteral("Add keyd"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.13"));
        QCOMPARE(doc.valueAt(QStringLiteral("/$schema")).toString(), SchemaModel::schemaIdOf(QStringLiteral("0.13")));
        QCOMPARE(doc.jsonAt(QStringLiteral("/targets/keyd")), QStringLiteral("{}"));
        QByteArray expected = bytes;
        expected.replace("\"kbl\": \"0.12\"", "\"kbl\": \"0.13\"").replace("/schema/0.12/", "/schema/0.13/");
        QCOMPARE(doc.bytes().replace(",\n    \"keyd\": {}", ""), expected);
        // Removing keyd keeps 0.13 (the file stays valid); Undo of the add goes back to the 0.12 bytes.
        QVERIFY(doc.removeTarget(QStringLiteral("keyd")));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.13"));
        doc.undo();
        doc.undo();
        QCOMPARE(doc.bytes(), bytes);
        doc.redo();
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.13"));
        // Another output on a 0.12 file keeps 0.12.
        doc.undo();
        QVERIFY(doc.addTarget(QStringLiteral("xkb")));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.12"));
        // A 0.13 file: keyd adds only itself.
        KblDocument v13;
        v13.setSchema(&schema);
        QVERIFY(v13.open(data("keyd-latin-deadkey.kbl.json")));
        QVERIFY(v13.removeTarget(QStringLiteral("keyd")));
        const QByteArray without = v13.bytes();
        QVERIFY(v13.addTarget(QStringLiteral("keyd")));
        QCOMPARE(v13.formatVersion(), QStringLiteral("0.13"));
        v13.undo();
        QCOMPARE(v13.bytes(), without);
        // No `$schema`: only `kbl` changes.
        QByteArray bare = bytes;
        bare.replace("  \"$schema\": \"https://yakbd.github.io/kbl-spec/schema/0.12/kbl.schema.json\",\n", "");
        QVERIFY(bare != bytes);
        KblDocument noId;
        noId.setSchema(&schema);
        QVERIFY(noId.loadBytes(bare, QStringLiteral("y.kbl.json"), true));
        QVERIFY(noId.addTarget(QStringLiteral("keyd")));
        QCOMPARE(noId.formatVersion(), QStringLiteral("0.13"));
        QVERIFY(!noId.exists(QStringLiteral("/$schema")));
    }

    // A fill (takeFrom) replaces what the file has and adds missing positions only; a member inside an output the
    // file does not add (targets.via) does not come in.
    void takeFromFills()
    {
        QFile f(data("minimal-qwerty.kbl.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll();
        KblDocument doc;
        QVERIFY(doc.loadBytes(bytes, QStringLiteral("x.kbl.json"), true));
        QVERIFY(doc.addTarget(QStringLiteral("qmk")));
        const QByteArray added = doc.bytes();
        ParseError e;
        JPtr filled = parseValue(R"({"kbl": "0.12", "positions": {"KeyQ": {"scanCode": "99"}, "Extra1": {}},
            "targets": {"qmk": {"layout": "LAYOUT_x", "keys": [{"position": "Extra1"}], "keymap": "pinned"},
                        "via": {"vendorId": "0x1234"}}})", &e);
        QCOMPARE(doc.takeFrom(filled, {QStringLiteral("/targets/qmk/layout"), QStringLiteral("/targets/qmk/keys"),
                                       QStringLiteral("/targets/via/vendorId")},
                              QStringLiteral("/positions"), QStringLiteral("Fill board")),
                 3);
        QCOMPARE(doc.valueAt(QStringLiteral("/targets/qmk/layout")).toString(), QStringLiteral("LAYOUT_x"));
        QVERIFY(!doc.exists(QStringLiteral("/targets/qmk/keymap")) && !doc.exists(QStringLiteral("/targets/via")));
        QVERIFY(doc.exists(QStringLiteral("/positions/Extra1")));
        QCOMPARE(doc.valueAt(QStringLiteral("/positions/KeyQ/scanCode")).toString(), QStringLiteral("10")); // kept
        // The same fill again changes nothing; another layout replaces the one there.
        QCOMPARE(doc.takeFrom(filled, {QStringLiteral("/targets/qmk/layout")}, {}, QStringLiteral("Fill board")), 0);
        JPtr other = parseValue(R"({"kbl": "0.12", "targets": {"qmk": {"layout": "LAYOUT_y"}}})", &e);
        QCOMPARE(doc.takeFrom(other, {QStringLiteral("/targets/qmk/layout")}, {}, QStringLiteral("Fill board")), 1);
        QCOMPARE(doc.valueAt(QStringLiteral("/targets/qmk/layout")).toString(), QStringLiteral("LAYOUT_y"));
        // The host table is core data (top-level hostLayout).
        JPtr host = parseValue(R"({"hostLayout": {"name": "US", "characters": {"a": "KeyA"}}})", &e);
        QCOMPARE(doc.takeFrom(host, {QStringLiteral("/hostLayout")}, {}, QStringLiteral("Fill host table")), 1);
        QCOMPARE(doc.valueAt(QStringLiteral("/hostLayout/name")).toString(), QStringLiteral("US"));
        doc.undo();
        doc.undo();
        doc.undo();
        QCOMPARE(doc.bytes(), added);
    }

    // Every test file is format 0.12 or 0.13 and opens and serialises byte for byte.
    void testDataVersions()
    {
        const QStringList names = QDir(qEnvironmentVariable("YAKBD_TESTDATA")).entryList({QStringLiteral("*.kbl.json")}, QDir::Files);
        QVERIFY(names.size() >= 10);
        for (const QString &name : names) {
            KblDocument t;
            QVERIFY2(t.open(data(qPrintable(name))), qPrintable(name));
            QFile f(data(qPrintable(name)));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(t.bytes(), f.readAll());
            QVERIFY2(SchemaModel::versions().contains(t.formatVersion()), qPrintable(name));
        }
    }

    // Two formats, 0.12 and 0.13: the forms follow the file's version, any other version takes the latest. The $id is
    // what a file of that version names in "$schema".
    void schemaVersions()
    {
        SchemaModel s;
        QCOMPARE(s.version(), QStringLiteral("0.13"));
        QCOMPARE(SchemaModel::versions(), (QStringList{QStringLiteral("0.12"), QStringLiteral("0.13")}));
        QCOMPARE(SchemaModel::latestVersion(), QStringLiteral("0.13"));
        QSignalSpy changed(&s, &SchemaModel::versionChanged);
        s.setVersion(QStringLiteral("0.8"));
        QCOMPARE(s.version(), QStringLiteral("0.13"));
        QCOMPARE(changed.size(), 0);
        s.setVersion(QStringLiteral("0.12"));
        QCOMPARE(s.version(), QStringLiteral("0.12"));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(s.schemaId(), QStringLiteral("https://yakbd.github.io/kbl-spec/schema/0.12/kbl.schema.json"));
        // Where an output is first: keyd in 0.13, the others in 0.12 already.
        QCOMPARE(SchemaModel::versionForTarget(QStringLiteral("0.12"), QStringLiteral("keyd")), QStringLiteral("0.13"));
        QCOMPARE(SchemaModel::versionForTarget(QStringLiteral("0.13"), QStringLiteral("keyd")), QStringLiteral("0.13"));
        QCOMPARE(SchemaModel::versionForTarget(QStringLiteral("0.12"), QStringLiteral("kanata")), QStringLiteral("0.12"));
        QCOMPARE(SchemaModel::versionForTarget(QStringLiteral("0.12"), QStringLiteral("nothing")), QString());
        QCOMPARE(SchemaModel::versionForTarget(QStringLiteral("0.8"), QStringLiteral("keyd")), QString());
        QCOMPARE(SchemaModel::schemaIdOf(QStringLiteral("0.13")), QStringLiteral("https://yakbd.github.io/kbl-spec/schema/0.13/kbl.schema.json"));
        QCOMPARE(s.requiredMembers(QStringLiteral("/targets/windows/indicatorIcon")), QStringList{QStringLiteral("ico")});
        QCOMPARE(SchemaModel::schemaIdOf(QStringLiteral("0.12")), QStringLiteral("https://yakbd.github.io/kbl-spec/schema/0.12/kbl.schema.json"));
        QCOMPARE(SchemaModel::schemaIdOf(QStringLiteral("0.4")), QString());
    }

    // Touch views: sets with their device class (derived when the file names none), rows laid out by SPEC §9.4.
    void touchViews()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("touch-onscreen-targets.kbl.json")));
        const QVariantList sets = doc.touchSets();
        QCOMPARE(sets.size(), 2);
        QCOMPARE(sets[0].toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Phone"));
        QCOMPARE(sets[1].toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Tablet · from 100 mm"));
        QVERIFY(sets[0].toMap().value(QStringLiteral("systemRow")).toBool());
        QCOMPARE(doc.touchLayers(0).size(), 4);
        // Phone base: 10 keys of width 1 in rows 1-2; row 3 has shift and bksp of 1.5: 11 units, the widest.
        const QVariantMap lay = doc.touchLayout(0, 0);
        QCOMPARE(lay.value(QStringLiteral("units")).toDouble(), 11.0);
        const QVariantList rows = lay.value(QStringLiteral("rows")).toList();
        QCOMPARE(rows.size(), 3);
        const QVariantList r0 = rows[0].toMap().value(QStringLiteral("keys")).toList();
        QCOMPARE(r0[0].toMap().value(QStringLiteral("x")).toDouble(), 0.5); // no stretch key: centred
        const QVariantMap a = rows[1].toMap().value(QStringLiteral("keys")).toList()[0].toMap();
        QCOMPARE(a.value(QStringLiteral("id")).toString(), QStringLiteral("a"));
        QCOMPARE(a.value(QStringLiteral("hint")).toString(), QStringLiteral("å"));
        QCOMPARE(a.value(QStringLiteral("longPress")).toInt(), 2);
        const QVariantList r2 = rows[2].toMap().value(QStringLiteral("keys")).toList();
        QCOMPARE(r2[0].toMap().value(QStringLiteral("label")).toString(), QStringLiteral("⇧"));
        QCOMPARE(r2[8].toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("deadKey"));
        QCOMPARE(r2[8].toMap().value(QStringLiteral("label")).toString(), QStringLiteral("´"));
        // Tablet base: the space key stretches over what its row leaves; rowHeights give the heights.
        const QVariantMap tab = doc.touchLayout(1, 0);
        const QVariantList trow = tab.value(QStringLiteral("rows")).toList();
        QCOMPARE(trow[3].toMap().value(QStringLiteral("height")).toDouble(), 1.2);
        QCOMPARE(tab.value(QStringLiteral("heightUnits")).toDouble(), 4.2);
        double sum = 0;
        for (const QVariant &k : trow[3].toMap().value(QStringLiteral("keys")).toList())
            sum += k.toMap().value(QStringLiteral("w")).toDouble();
        QCOMPARE(sum, tab.value(QStringLiteral("units")).toDouble());
        const QVariantMap key = doc.touchKey(QStringLiteral("a"));
        QCOMPARE(key.value(QStringLiteral("longPress")).toStringList(), (QStringList{QStringLiteral("aRing"), QStringLiteral("aeLig")}));
        QCOMPARE(key.value(QStringLiteral("longPressDefault")).toString(), QStringLiteral("aRing"));
        QCOMPARE(key.value(QStringLiteral("uses")).toInt(), 2);
        QVERIFY(doc.touchKey(QStringLiteral("q")).value(QStringLiteral("implied")).toBool());
    }

    // Touch edits: each one undo step, an implied key gets its definition with the first change, rowHeights keep one
    // entry per row, and removing the long-press default from the list clears it. Undo restores the bytes.
    void touchEdits()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("touch-onscreen-targets.kbl.json")));
        const QByteArray original = doc.bytes();
        // Long press on an implied key: "q" is defined, "ü" (no such key) is defined with output ü, one step.
        doc.setTouchKeyList(QStringLiteral("q"), QStringLiteral("longPressKeyIds"), {QStringLiteral("aRing"), QStringLiteral("ü")});
        QCOMPARE(doc.valueAt(QStringLiteral("/keys/q/output")).toString(), QStringLiteral("q"));
        QCOMPARE(doc.valueAt(QStringLiteral("/keys/ü/output")).toString(), QStringLiteral("ü"));
        QCOMPARE(doc.touchKey(QStringLiteral("q")).value(QStringLiteral("longPress")).toStringList().size(), 2);
        doc.undo();
        QCOMPARE(doc.bytes(), original);
        // The default leaves with its entry.
        doc.setTouchKeyList(QStringLiteral("a"), QStringLiteral("longPressKeyIds"), {QStringLiteral("aeLig"), QStringLiteral("aRing")});
        QCOMPARE(doc.touchKey(QStringLiteral("a")).value(QStringLiteral("longPressDefault")).toString(), QStringLiteral("aRing"));
        doc.setTouchKeyList(QStringLiteral("a"), QStringLiteral("longPressKeyIds"), {QStringLiteral("aeLig")});
        QVERIFY(!doc.exists(QStringLiteral("/keys/a/longPressDefaultKeyId")));
        doc.setTouchKeyValue(QStringLiteral("a"), QStringLiteral("longPressDefaultKeyId"), QStringLiteral("aeLig"));
        QCOMPARE(doc.valueAt(QStringLiteral("/keys/a/longPressDefaultKeyId")).toString(), QStringLiteral("aeLig"));
        doc.setTouchKeyList(QStringLiteral("a"), QStringLiteral("longPressKeyIds"), {});
        QVERIFY(!doc.exists(QStringLiteral("/keys/a/longPressKeyIds")));
        QVERIFY(!doc.exists(QStringLiteral("/keys/a/longPressDefaultKeyId")));
        doc.setTouchKeyValue(QStringLiteral("a"), QStringLiteral("output"), QStringLiteral("ä"));
        doc.setTouchKeyValue(QStringLiteral("acute"), QStringLiteral("output"), QStringLiteral("x"));
        QVERIFY(!doc.exists(QStringLiteral("/keys/acute/deadKey")));
        doc.setTouchKeyValue(QStringLiteral("q"), QStringLiteral("width"), 1.5);
        QCOMPARE(doc.valueAt(QStringLiteral("/keys/q/width")).toDouble(), 1.5);
        // Rows: tablet base has rowHeights; adding, moving and removing rows keeps one entry per row.
        doc.insertTouchRow(1, 0, 1);
        QCOMPARE(doc.countAt(QStringLiteral("/touch/1/layers/0/rows")), 5);
        QCOMPARE(doc.countAt(QStringLiteral("/touch/1/layers/0/rowHeights")), 5);
        doc.setTouchRowHeight(1, 0, 1, 0.5);
        doc.moveTouchRow(1, 0, 1, 4);
        QCOMPARE(doc.valueAt(QStringLiteral("/touch/1/layers/0/rowHeights/4")).toDouble(), 0.5);
        QCOMPARE(doc.valueAt(QStringLiteral("/touch/1/layers/0/rows/4/0")).toString(), QStringLiteral("gap"));
        doc.removeTouchRow(1, 0, 4);
        QCOMPARE(doc.countAt(QStringLiteral("/touch/1/layers/0/rowHeights")), 4);
        // A layer without rowHeights gets one entry per row on the first height.
        doc.setTouchRowHeight(0, 0, 2, 1.25);
        QCOMPARE(doc.countAt(QStringLiteral("/touch/0/layers/0/rowHeights")), 3);
        // Keys in rows: insert, move within and across rows, replace, remove.
        doc.insertTouchKey(0, 0, 0, 0, QStringLiteral("1"));
        QCOMPARE(doc.valueAt(QStringLiteral("/touch/0/layers/0/rows/0/0")).toString(), QStringLiteral("1"));
        QVERIFY(doc.moveTouchKey(0, 0, 0, 0, 0, 3));
        QCOMPARE(doc.valueAt(QStringLiteral("/touch/0/layers/0/rows/0/3")).toString(), QStringLiteral("1"));
        QVERIFY(doc.moveTouchKey(0, 0, 0, 3, 1, 0));
        QCOMPARE(doc.valueAt(QStringLiteral("/touch/0/layers/0/rows/1/0")).toString(), QStringLiteral("1"));
        QCOMPARE(doc.countAt(QStringLiteral("/touch/0/layers/0/rows/0")), 10);
        doc.placeTouchKey(0, 0, 1, 0, QStringLiteral("2"));
        doc.removeTouchKey(0, 0, 1, 0);
        QCOMPARE(doc.countAt(QStringLiteral("/touch/0/layers/0/rows/1")), 10);
        // Flicks: a key gets a flick of its own; removing the last segment removes it again.
        doc.setFlickSegments(QStringLiteral("e"), {QVariantMap{{QStringLiteral("directions"), QStringLiteral("ne")}, {QStringLiteral("keyId"), QStringLiteral("3")}}});
        QCOMPARE(doc.valueAt(QStringLiteral("/keys/e/flickId")).toString(), QStringLiteral("e"));
        QCOMPARE(doc.flickSegments(QStringLiteral("e")).size(), 1);
        doc.setFlickSegments(QStringLiteral("e"), {});
        QVERIFY(!doc.exists(QStringLiteral("/flicks/e")));
        QVERIFY(!doc.exists(QStringLiteral("/keys/e/flickId")));
        // A character that names no key, added to a row, is defined as the key that types it (one step); a longer id
        // is placed as it is.
        doc.insertTouchKey(0, 0, 0, 0, QStringLiteral("€"));
        QCOMPARE(doc.valueAt(QStringLiteral("/keys/€/output")).toString(), QStringLiteral("€"));
        doc.undo();
        QVERIFY(!doc.exists(QStringLiteral("/keys/€")));
        doc.insertTouchKey(0, 0, 0, 0, QStringLiteral("euroSign"));
        QVERIFY(!doc.exists(QStringLiteral("/keys/euroSign")));
        QCOMPARE(doc.addTouchLayer(0, QStringLiteral("base")), QStringLiteral("The set has a layer “base” already"));
        QVERIFY(doc.addTouchLayer(0, QStringLiteral("emoji")).isEmpty());
        while (doc.canUndo())
            doc.undo();
        QCOMPARE(doc.bytes(), original);

        // A file without touch sets gets one with a base layer of letters.
        KblDocument hw;
        QVERIFY(hw.open(data("minimal-qwerty.kbl.json")));
        hw.addTouchSet();
        QCOMPARE(hw.touchSets().size(), 1);
        QCOMPARE(hw.touchLayout(0, 0).value(QStringLiteral("rows")).toList().size(), 3);
        QCOMPARE(hw.formatVersion(), QStringLiteral("0.12"));
    }

    // The Android, iOS and Keyman target forms: lists of mixed items and maps are JSON fields, never rewritten as lists of strings.
    void jsonFieldsInTargetForms()
    {
        SchemaModel s;
        auto kind = [&](const char *obj, const char *name) {
            for (const QVariant &f : s.fields(s.schemaFor(QLatin1String(obj))))
                if (f.toMap().value(QStringLiteral("name")).toString() == QLatin1String(name))
                    return f.toMap().value(QStringLiteral("kind")).toString();
            return QString();
        };
        QCOMPARE(kind("/targets/androidime", "systemRow"), QStringLiteral("json"));
        QCOMPARE(kind("/targets/androidime", "returnKeyLabels"), QStringLiteral("json"));
        QCOMPARE(kind("/targets/ios", "systemRow"), QStringLiteral("json"));
        QCOMPARE(kind("/targets/android", "keys"), QStringLiteral("json"));
        QCOMPARE(kind("/targets/keyman", "route"), QStringLiteral("enum"));
        QCOMPARE(kind("/targets/android", "keyboardLocale"), QStringLiteral("stringList"));
    }
    void schemaFields()
    {
        SchemaModel s;
        const QVariantList meta = s.fields(QStringLiteral("/properties/metadata"));
        QVERIFY(meta.size() > 10);
        QCOMPARE(meta[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("id")); // schema order
        QVERIFY(meta[0].toMap().value(QStringLiteral("required")).toBool());
        QCOMPARE(meta[0].toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("string"));
        QString nameKind;
        for (const QVariant &f : meta)
            if (f.toMap().value(QStringLiteral("name")) == QLatin1String("name"))
                nameKind = f.toMap().value(QStringLiteral("kind")).toString();
        QCOMPARE(nameKind, QStringLiteral("string")); // a $ref to Text
        const QVariantList win = s.fields(s.schemaFor(QStringLiteral("/targets/windows")));
        QVariantMap builds, localeFlags, dllName;
        for (const QVariant &f : win) {
            const QVariantMap m = f.toMap();
            if (m.value(QStringLiteral("name")) == QLatin1String("builds"))
                builds = m;
            if (m.value(QStringLiteral("name")) == QLatin1String("localeFlags"))
                localeFlags = m;
            if (m.value(QStringLiteral("name")) == QLatin1String("dllName"))
                dllName = m;
        }
        QCOMPARE(builds.value(QStringLiteral("kind")).toString(), QStringLiteral("enumSet"));
        QCOMPARE(localeFlags.value(QStringLiteral("kind")).toString(), QStringLiteral("object"));
        QVERIFY(!dllName.value(QStringLiteral("pattern")).toString().isEmpty());
        QVERIFY(!s.describe(QStringLiteral("/settings/capsLockFallback")).isEmpty());
    }

    void reportPointers()
    {
        const QByteArray json = R"({"format":1,"input":{"file":"a.kbl.json","format":"kbl.json"},"entries":[
          {"class":"diagnostic","severity":"error","kind":"kbl.schema","where":{"file":"a.kbl.json","pointer":"/hardware/layers/0/id"},"message":"m1"},
          {"class":"defaulted","severity":"accept","kind":"windowsDefault.dllName","where":{"pointer":"/targets/windows/dllName"},"message":"m2","detail":{"value":"x"}},
          {"class":"loss","severity":"warning","kind":"general.touchDropped","where":{"path":"DLL"},"message":"m3"},
          {"class":"diagnostic","severity":"error","kind":"kbl.json","where":{"file":"other.klc","line":4},"message":"m4"}]})";
        ReportModel r;
        QVERIFY(r.load(json, QStringLiteral("validate")));
        QCOMPARE(r.errorCount(), 2);
        QCOMPARE(r.warningCount(), 1);
        QCOMPARE(r.defaultCount(), 1);
        QCOMPARE(r.lossCount(), 1);
        const auto &e = r.entries();
        QCOMPARE(e[0].pointer, QStringLiteral("/hardware/layers/0/id"));
        QCOMPARE(e[1].pointer, QStringLiteral("/targets/windows/dllName"));
        QVERIFY(e[2].pointer.isEmpty()); // where.path is a label
        QVERIFY(e[3].pointer.isEmpty()); // another file
        r.setFilter(QStringLiteral("problems"));
        QCOMPARE(r.rowCount(), 3);
        r.setFilter(QStringLiteral("defaults"));
        QCOMPARE(r.rowCount(), 1);
        QCOMPARE(r.data(r.index(0), ReportModel::DetailRole).toString(), QStringLiteral("{\"value\":\"x\"}"));
    }

    // A diagnostic warning (yakbd 0.6's installer.supplies) is a warning and a problem, not a loss, and blocks nothing.
    // An editor note that yields is left out while the CLI reports at its pointer; one that does not stays.
    void reportInstallerSupplies()
    {
        const QString ptr = QStringLiteral("/targets/windows/registration/langId");
        const QByteArray json = R"({"format":1,"input":{"file":"a.kbl.json","format":"kbl.json"},"entries":[
          {"class":"diagnostic","severity":"warning","kind":"installer.supplies","where":{"pointer":"/targets/windows/registration/langId","missing":true},"message":"m"}]})";
        ReportModel r;
        ReportEntry note;
        note.entryClass = QStringLiteral("diagnostic");
        note.severity = QStringLiteral("info");
        note.pointer = ptr;
        note.message = QStringLiteral("note");
        note.yields = true;
        r.setNote(note);
        QCOMPARE(r.total(), 1);
        QVERIFY(r.load(json, QStringLiteral("validate")));
        QCOMPARE(r.errorCount(), 0);
        QCOMPARE(r.warningCount(), 1);
        QCOMPARE(r.lossCount(), 0);
        QCOMPARE(r.problemCount(), 1);
        QCOMPARE(r.total(), 1);
        QVERIFY(r.hasNote());
        QCOMPARE(r.entries()[0].pointer, ptr);
        QVERIFY(r.entries()[0].missing);
        note.yields = false;
        r.setNote(note);
        QCOMPARE(r.total(), 2);
        QVERIFY(r.load(json, QStringLiteral("validate")));
        QCOMPARE(r.total(), 2);
    }

    // An import's entries stay, marked "import", through the reports that follow, in their tabs and counts, until
    // dropImport (the file was saved) or clear (another document); a failed import's are not carried on. Problems
    // holds what needs attention: an info (how the import handled a key) is in All only.
    void reportKeepsImport()
    {
        const QByteArray import = R"({"format":1,"input":{"file":"x.dll","format":"dll"},"entries":[
          {"class":"diagnostic","severity":"info","kind":"dll.sharedVK","where":{"file":"x.dll","path":"/positions/sc7C"},"message":"i"},
          {"class":"loss","severity":"warning","kind":"dll.resourceDropped","where":{"file":"x.dll"},"message":"w"},
          {"class":"loss","severity":"accept","kind":"dll.containerIgnored","where":{"file":"x.dll"},"message":"a"}]})";
        const QByteArray validate = R"({"format":1,"input":{"file":"x.kbl.json","format":"kbl.json"},"entries":[
          {"class":"loss","severity":"warning","kind":"windows.x","where":{"pointer":"/positions/A"},"message":"v"},
          {"class":"defaulted","severity":"accept","kind":"windowsDefault.dllName","where":{"pointer":"/targets/windows/dllName","missing":true},"message":"d"}]})";
        ReportModel r;
        QVERIFY(r.load(import, QStringLiteral("import")));
        QVERIFY(r.hasImport());
        QCOMPARE(r.problemCount(), 1);
        QVERIFY(r.load(validate, QStringLiteral("validate")));
        QCOMPARE(r.source(), QStringLiteral("validate"));
        QCOMPARE(r.total(), 5);
        QCOMPARE(r.warningCount(), 2);
        QCOMPARE(r.lossCount(), 3);
        QCOMPARE(r.defaultCount(), 1);
        QCOMPARE(r.problemCount(), 2);
        int fromImport = 0;
        for (const ReportEntry &e : r.entries()) {
            QCOMPARE(e.fromImport, e.source == QLatin1String("import"));
            fromImport += e.fromImport;
            if (e.fromImport)
                QVERIFY(e.pointer.isEmpty()); // in the source file, not the document
        }
        QCOMPARE(fromImport, 3);
        r.setFilter(QStringLiteral("problems"));
        QStringList kinds;
        for (int i = 0; i < r.rowCount(); ++i)
            kinds << r.index(i).data(ReportModel::KindRole).toString();
        QCOMPARE(kinds, (QStringList{"windows.x", "dll.resourceDropped"}));
        QCOMPARE(r.index(1).data(ReportModel::SourceRole).toString(), QStringLiteral("import"));
        r.setFilter(QStringLiteral("all"));
        QCOMPARE(r.rowCount(), 5);
        // A second check: still there, once.
        QVERIFY(r.load(validate, QStringLiteral("validate")));
        QCOMPARE(r.total(), 5);
        // Saved: gone at once and from later reports.
        r.dropImport();
        QCOMPARE(r.total(), 2);
        QVERIFY(!r.hasImport());
        QVERIFY(r.load(validate, QStringLiteral("validate")));
        QCOMPARE(r.total(), 2);
        // A failed import: its report shows, the next check is the document's own.
        QVERIFY(r.load(import, QStringLiteral("import")));
        r.dropImport(false);
        QCOMPARE(r.total(), 3);
        QVERIFY(r.load(validate, QStringLiteral("validate")));
        QCOMPARE(r.total(), 2);
        // Another document.
        QVERIFY(r.load(import, QStringLiteral("import")));
        r.clear();
        QVERIFY(r.load(validate, QStringLiteral("validate")));
        QCOMPARE(r.total(), 2);
    }

    // Report format 1 (docs/report-file.md of yakbd-cli): pointers only in where.pointer; nothing else is read.
    void reportFormat1()
    {
        const QByteArray json = R"({"format":1,"tool":{"name":"yakbd","version":"0.4.0"},"command":"validate",
          "input":{"file":"x.kbl.json","format":"kbl.json"},"entries":[
          {"class":"defaulted","severity":"accept","kind":"windowsDefault.dllName","where":{"pointer":"/targets/windows/dllName","missing":true},"message":"m1","detail":{"value":"x"}},
          {"class":"loss","severity":"warning","kind":"windows.x","where":{"path":"/looks/like/a/pointer"},"message":"m2"},
          {"class":"diagnostic","severity":"error","kind":"kbl.schema","where":{"pointer":"/hardware/layers/0/bindings/a~1b"},"message":"m3"}]})";
        ReportModel r;
        QVERIFY(r.load(json, QStringLiteral("validate")));
        QCOMPARE(r.toolVersion(), QStringLiteral("0.4.0"));
        const auto &e = r.entries();
        QCOMPARE(e[0].pointer, QStringLiteral("/targets/windows/dllName"));
        QVERIFY(e[0].missing);
        QVERIFY(e[1].pointer.isEmpty()); // where.path never points into the document in format 1
        QCOMPARE(splitPointer(e[2].pointer).last(), QStringLiteral("a/b"));

        // A conversion report (input .klc): nothing points into the open document.
        const QByteArray klc = R"({"format":1,"input":{"file":"a.klc","format":"klc"},"entries":[
          {"class":"loss","severity":"accept","kind":"klc.impliedRows","where":{"path":"/hardware/layers/0","file":"a.klc","line":3},"message":"m"}]})";
        QVERIFY(r.load(klc, QStringLiteral("import")));
        QVERIFY(r.entries()[0].pointer.isEmpty());

        // A report without "format" (or of another format) is not read.
        QVERIFY(!r.load(R"({"entries":[{"class":"loss","severity":"warning","kind":"x","message":"m"}]})", QStringLiteral("validate")));
        QVERIFY(!r.load(R"({"format":2,"entries":[]})", QStringLiteral("validate")));
    }

    // With the schema, a set that creates an object creates its other required members too, and clearing a required
    // member (or the last member) of an optional object removes the object; each is one undo step.
    void noPartialObjects()
    {
        SchemaModel schema;
        KblDocument doc;
        doc.setSchema(&schema);
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        const QByteArray original = doc.bytes();
        const QString obj = QStringLiteral("/targets/windows/keyboardType");
        QVERIFY(!doc.exists(obj));

        doc.setValueAt(obj + QStringLiteral("/subType"), 2);
        QCOMPARE(doc.undoStack()->count(), 1);
        QCOMPARE(doc.jsonAt(obj).simplified(), QStringLiteral("{ \"subType\": 2, \"type\": 0 }"));
        doc.setValueAt(obj + QStringLiteral("/type"), 4);
        doc.removeAt(obj + QStringLiteral("/type")); // a required member of an optional object
        QVERIFY(!doc.exists(obj));
        QVERIFY(doc.exists(QStringLiteral("/targets/windows")));
        doc.undo();
        QCOMPARE(doc.jsonAt(obj).simplified(), QStringLiteral("{ \"subType\": 2, \"type\": 4 }"));
        doc.undo();
        doc.undo();
        QCOMPARE(doc.bytes(), original);

        // The last member of an optional object: the object goes.
        const QString reg = QStringLiteral("/targets/windows/registration");
        doc.setValueAt(reg + QStringLiteral("/langId"), QStringLiteral("0438"));
        QVERIFY(doc.exists(reg));
        if (doc.keysAt(reg) == QStringList{QStringLiteral("langId")}) {
            doc.removeAt(reg + QStringLiteral("/langId"));
            QVERIFY(!doc.exists(reg));
        }
        // A member of a required object stays a member: metadata keeps the rest.
        doc.removeAt(QStringLiteral("/metadata/name"));
        QVERIFY(doc.exists(QStringLiteral("/metadata/id")));

        // An array item or a map entry is not an optional object: clearing its members leaves the item in place.
        const QString tables = QStringLiteral("/targets/windows/dispatcher/tables");
        QVERIFY(doc.setJsonAt(tables, QStringLiteral("[{\"dllName\": \"a.dll\", \"type\": 4, \"subType\": 0}]")).isEmpty());
        doc.removeAt(tables + QStringLiteral("/0/dllName"));
        QCOMPARE(doc.countAt(tables), 1);
        QCOMPARE(doc.keysAt(tables + QStringLiteral("/0")), (QStringList{QStringLiteral("type"), QStringLiteral("subType")}));
        QVERIFY(doc.setJsonAt(QStringLiteral("/keys/testKey"), QStringLiteral("{\"output\": \"x\"}")).isEmpty());
        doc.removeAt(QStringLiteral("/keys/testKey/output"));
        QVERIFY(doc.exists(QStringLiteral("/keys/testKey")));

        // Without the schema an edit changes only what it names.
        KblDocument plain;
        QVERIFY(plain.open(data("minimal-qwerty.kbl.json")));
        plain.setValueAt(obj + QStringLiteral("/type"), 4);
        QCOMPARE(plain.keysAt(obj), QStringList{QStringLiteral("type")});
        QVERIFY(plain.fixFor(obj).isEmpty());
    }

    // The fix for an object that lacks required members: add them (their values), or remove an empty optional object.
    void fixRequiredMembers()
    {
        SchemaModel schema;
        KblDocument doc;
        doc.setSchema(&schema);
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        const QString obj = QStringLiteral("/targets/windows/keyboardType");
        QVERIFY(doc.fixFor(obj).isEmpty());
        QVERIFY(doc.setJsonAt(obj, QStringLiteral("{\"type\": 4}")).isEmpty());
        QCOMPARE(doc.fixFor(obj), QStringLiteral("Add subType 0"));
        const int n = doc.undoStack()->index();
        QVERIFY(doc.applyFix(obj));
        QCOMPARE(doc.undoStack()->index(), n + 1);
        QCOMPARE(doc.jsonAt(obj).simplified(), QStringLiteral("{ \"type\": 4, \"subType\": 0 }"));
        QVERIFY(doc.fixFor(obj).isEmpty());
        QVERIFY(doc.setJsonAt(obj, QStringLiteral("{}")).isEmpty());
        QCOMPARE(doc.fixFor(obj), QStringLiteral("Remove the empty keyboardType"));
        QVERIFY(doc.applyFix(obj));
        QVERIFY(!doc.exists(obj));
        // A required object is never removed; a member without a valid value to create is not offered.
        QVERIFY(doc.setJsonAt(QStringLiteral("/metadata"), QStringLiteral("{}")).isEmpty());
        QVERIFY(doc.fixFor(QStringLiteral("/metadata")).isEmpty());
        QVERIFY(!doc.applyFix(QStringLiteral("/metadata")));
    }

    // A report entry's detail.fix (JSON Patch operations from the CLI): offered while every operation applies,
    // labelled from the operations, applied as one undo step that leaves the other bytes alone; undo restores the file.
    void fixFromReportDetail()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        const QByteArray before = doc.bytes();
        QVERIFY(doc.setJsonAt(QStringLiteral("/positions/NumLock"), QStringLiteral("{\"scanCode\": \"45\", \"name\": \"PAUSE\"}")).isEmpty());
        QVERIFY(doc.setJsonAt(QStringLiteral("/positions/scE045"), QStringLiteral("{\"scanCode\": \"E045\", \"name\": \"NUM LOCK\"}")).isEmpty());
        const QString at = QStringLiteral("/positions/scE045/name");
        const QString detail = QStringLiteral(
            R"({"fix":[{"op":"add","path":"/positions/Pause","value":{"scanCode":"E11D"}},)"
            R"({"from":"/positions/NumLock/name","op":"move","path":"/positions/Pause/name"},)"
            R"({"from":"/positions/scE045/name","op":"move","path":"/positions/NumLock/name"},)"
            R"({"op":"remove","path":"/positions/scE045"}],"positions":["NumLock","scE045"]})");
        const QByteArray old = doc.bytes();
        QCOMPARE(doc.fixFor(at, detail),
                 QStringLiteral("Add Pause, move NumLock/name to Pause/name, move scE045/name to NumLock/name, remove scE045"));
        QCOMPARE(doc.bytes(), old); // asking changes nothing
        QVERIFY(doc.fixFor(at).isEmpty()); // a string member has no object repair
        const int n = doc.undoStack()->index();
        QVERIFY(doc.applyFix(at, detail));
        QCOMPARE(doc.undoStack()->index(), n + 1);
        QCOMPARE(doc.valueAt(QStringLiteral("/positions/NumLock/name")).toString(), QStringLiteral("NUM LOCK"));
        QCOMPARE(doc.valueAt(QStringLiteral("/positions/Pause/name")).toString(), QStringLiteral("PAUSE"));
        QCOMPARE(doc.valueAt(QStringLiteral("/positions/Pause/scanCode")).toString(), QStringLiteral("E11D"));
        QVERIFY(!doc.exists(QStringLiteral("/positions/scE045")));
        QVERIFY(doc.fixFor(at, detail).isEmpty()); // applied: scE045 is gone, the button hides
        QVERIFY(!doc.applyFix(at, detail));
        doc.undo();
        QCOMPARE(doc.bytes(), old);
        QVERIFY(!doc.fixFor(at, detail).isEmpty());
        doc.undo();
        doc.undo();
        QCOMPARE(doc.bytes(), before);
        // An operation that does not apply (here: no scE045) offers nothing; unknown operations neither.
        QVERIFY(doc.fixFor(at, detail).isEmpty());
        QVERIFY(doc.fixFor(at, QStringLiteral(R"({"fix":[{"op":"copy","from":"/kbl","path":"/x"}]})")).isEmpty());
        QVERIFY(doc.fixFor(at, QStringLiteral("not json")).isEmpty());
    }
};

QTEST_MAIN(TestDocument)
#include "tst_document.moc"
