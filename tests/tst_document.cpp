// The editor's views and edits of a layout, without the CLI.
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTest>

using namespace kbl;

static QString data(const char *name)
{
    return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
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
        QCOMPARE(doc.valueAt(QStringLiteral("/kbl")).toString(), QStringLiteral("0.1"));
    }

    void schemaVersions()
    {
        SchemaModel s;
        QCOMPARE(s.versions(), KblDocument::kVersions);
        s.setVersion(QStringLiteral("0.1"));
        QVERIFY(s.schemaId().contains(QLatin1String("/schema/0.1/")));
        QCOMPARE(s.versionFor(QStringLiteral("/metadata/name")), QStringLiteral("0.1"));
        QCOMPARE(s.versionFor(QStringLiteral("/targets/macos")), QStringLiteral("0.2"));
        QCOMPARE(s.versionFor(QStringLiteral("/targets/xkb/symbolsName")), QStringLiteral("0.2"));
        // A 0.1 file still gets the forms of the 0.2-only targets (from the 0.2 schema).
        QVERIFY(!s.fields(s.schemaFor(QStringLiteral("/targets/macos"))).isEmpty());
        QVERIFY(!s.fields(s.schemaFor(QStringLiteral("/targets/xkb"))).isEmpty());
        QVERIFY(!s.describe(QStringLiteral("/targets/macos/layoutName")).isEmpty());
        s.setVersion(QStringLiteral("0.2"));
        QVERIFY(s.schemaId().contains(QLatin1String("/schema/0.2/")));
        QCOMPARE(s.versionFor(QStringLiteral("/targets/androidime/packageName")), QStringLiteral("0.3"));
        QCOMPARE(s.versionFor(QStringLiteral("/touch/0/orientation")), QStringLiteral("0.3"));
        QVERIFY(!s.fields(s.schemaFor(QStringLiteral("/targets/ios"))).isEmpty());
        s.setVersion(QStringLiteral("0.3"));
        QVERIFY(s.schemaId().contains(QLatin1String("/schema/0.3/")));
    }

    // The 0.2-only and 0.3-only members the document knows (SPEC §1.1) are the targets each schema adds, and the 0.3
    // kinds of older families are the kinds the 0.3 schema adds outside the families new in 0.3.
    void versionMembersMatchTheSchemas()
    {
        auto targets = [](const char *v) {
            QFile f(QStringLiteral(":/qt/qml/Yakbd/schema/%1/kbl.schema.json").arg(QLatin1String(v)));
            if (!f.open(QIODevice::ReadOnly))
                return QStringList();
            ParseError e;
            JPtr root = parseValue(f.readAll(), &e);
            QStringList out;
            if (JPtr p = resolve(root, QStringLiteral("/properties/targets/properties")))
                for (const auto &m : p->members)
                    out << QStringLiteral("/targets/") + m.key;
            return out;
        };
        auto added = [](const QStringList &newer, const QStringList &older) {
            QStringList out;
            for (const QString &t : newer)
                if (!older.contains(t))
                    out << t;
            return out;
        };
        const QStringList v1 = targets("0.1"), v2 = targets("0.2"), v3 = targets("0.3");
        QVERIFY(!v1.isEmpty());
        QCOMPARE(added(v2, v1), KblDocument::kVersion02Members);
        QCOMPARE(added(v3, v2), KblDocument::kVersion03Members);
        auto kinds = [](const char *v) {
            QFile f(QStringLiteral(":/qt/qml/Yakbd/schema/%1/kbl.schema.json").arg(QLatin1String(v)));
            ParseError e;
            JPtr root = f.open(QIODevice::ReadOnly) ? parseValue(f.readAll(), &e) : JPtr();
            QStringList out;
            if (JPtr p = resolve(root, QStringLiteral("/$defs/OnLoss/properties/kinds/propertyNames/enum")))
                for (const auto &i : p->items)
                    out << i->str;
            return out;
        };
        const QStringList k2 = kinds("0.2"), k3 = kinds("0.3");
        QVERIFY(k2.size() > 50);
        QStringList older03;
        for (const QString &k : added(k3, k2)) {
            // A kind whose family 0.3 adds raises the version by its family (each such family has a "fam.*" entry).
            const QString fam = k.section(QLatin1Char('.'), 0, 0);
            if (k.endsWith(QLatin1String(".*")) || k3.contains(fam + QStringLiteral(".*")) && !k2.contains(fam + QStringLiteral(".*")))
                continue;
            older03 << k;
        }
        QCOMPARE(older03, KblDocument::kKinds03);
    }

    void editsKeepTheLowestVersion()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        const QByteArray original = doc.bytes();
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.1"));
        // The first 0.2-only member raises kbl and $schema, in the same undo step.
        doc.setValueAt(QStringLiteral("/targets/macos/layoutName"), QStringLiteral("Demo"), QStringLiteral("Set layoutName"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.2"));
        QVERIFY(doc.valueAt(QStringLiteral("/$schema")).toString().endsWith(QLatin1String("/schema/0.2/kbl.schema.json")));
        QCOMPARE(doc.undoText(), QStringLiteral("Set layoutName"));
        doc.undo();
        QCOMPARE(doc.bytes(), original);
        doc.redo();
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.2"));
        // An unrelated edit keeps it; removing the last 0.2-only member lowers it again.
        doc.setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Renamed"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.2"));
        doc.removeAt(QStringLiteral("/targets/macos"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.1"));
        QVERIFY(doc.valueAt(QStringLiteral("/$schema")).toString().endsWith(QLatin1String("/schema/0.1/kbl.schema.json")));
        // A loss kind of a 0.2-only family in an onLoss policy needs 0.2 as well.
        doc.setJsonAt(QStringLiteral("/onLoss"), QStringLiteral(R"({"kinds": {"xkb.groupDropped": "error"}})"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.2"));
    }

    // 0.3 (SPEC §1.1): the 0.3 targets, the touch members marked 0.3 and the 0.3 kinds raise a file to 0.3; older touch
    // members (long press, multi-tap, widths) do not. Removing the last 0.3 member lowers it to what it still needs.
    void version03()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        doc.setJsonAt(QStringLiteral("/keys"), QStringLiteral(R"({"a": {"output": "a", "longPressKeyIds": ["b"], "width": 2}})"));
        doc.setJsonAt(QStringLiteral("/touch"), QStringLiteral(R"([{"layers": [{"id": "base", "rows": [["a", "b"]]}]}])"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.1"));
        doc.setValueAt(QStringLiteral("/keys/a/hint"), QStringLiteral("b"), QStringLiteral("Hint"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));
        QVERIFY(doc.valueAt(QStringLiteral("/$schema")).toString().endsWith(QLatin1String("/schema/0.3/kbl.schema.json")));
        doc.undo();
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.1"));
        for (const char *p : {"/touch/0/orientation", "/touch/0/deviceClass", "/touch/0/layers/0/returnLayerId"}) {
            doc.setValueAt(QLatin1String(p), QLatin1String(p).endsWith(QLatin1String("Class")) ? QStringLiteral("phone")
                                             : QLatin1String(p).endsWith(QLatin1String("orientation")) ? QStringLiteral("portrait")
                                                                                                  : QStringLiteral("base"));
            QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));
            doc.removeAt(QLatin1String(p));
            QCOMPARE(doc.formatVersion(), QStringLiteral("0.1"));
        }
        doc.setJsonAt(QStringLiteral("/touch/0/layers/0/rowHeights"), QStringLiteral("[1]"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));
        doc.undo();
        doc.setValueAt(QStringLiteral("/keys/a/function"), QStringLiteral("nextKeyboard"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));
        doc.setValueAt(QStringLiteral("/keys/a/function"), QStringLiteral("space"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.1"));
        // 0.2 and 0.3 members together: removing the 0.3 one lowers to 0.2.
        doc.setValueAt(QStringLiteral("/targets/macos/layoutName"), QStringLiteral("Demo"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.2"));
        doc.setValueAt(QStringLiteral("/targets/ios/appName"), QStringLiteral("Demo"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));
        doc.removeAt(QStringLiteral("/targets/ios"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.2"));
        doc.setJsonAt(QStringLiteral("/onLoss"), QStringLiteral(R"({"kinds": {"general.deviceClassDerived": "error"}})"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));
        doc.setJsonAt(QStringLiteral("/onLoss"), QStringLiteral(R"({"kinds": {"androidimeDefault.appName": "error"}})"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));

        // The 0.3 examples open and serialise byte for byte.
        for (const char *name : {"touch-onscreen-targets.kbl.json", "touch-qwerty.kbl.json"}) {
            KblDocument t;
            QVERIFY(t.open(data(name)));
            QFile f(data(name));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(t.bytes(), f.readAll());
            QCOMPARE(t.formatVersion(), QStringLiteral("0.3"));
            QCOMPARE(KblDocument::requiredVersion(t.node(QString())), QStringLiteral("0.3"));
        }
    }

    void versionOnlyChangesByEdits()
    {
        // A 0.2 file without 0.2-only members opens, saves and takes unrelated edits as 0.2 (a user may ask for a
        // higher version; the editor only lowers it when an edit removes the last 0.2-only member).
        QFile f(data("minimal-qwerty.kbl.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray bytes = f.readAll().replace("\"kbl\": \"0.1\"", "\"kbl\": \"0.2\"");
        KblDocument doc;
        QVERIFY(doc.loadBytes(bytes, QStringLiteral("x.kbl.json"), true));
        QCOMPARE(doc.bytes(), bytes);
        doc.setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Renamed"));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.2"));

        // A 0.2 example opens and serialises byte for byte; dropping its macOS target makes it 0.1.
        KblDocument mac;
        QVERIFY(mac.open(data("macos-option-deadkeys.kbl.json")));
        QFile m(data("macos-option-deadkeys.kbl.json"));
        QVERIFY(m.open(QIODevice::ReadOnly));
        QCOMPARE(mac.bytes(), m.readAll());
        QCOMPARE(mac.formatVersion(), QStringLiteral("0.2"));
        mac.removeAt(QStringLiteral("/targets/macos"));
        QCOMPARE(mac.formatVersion(), QStringLiteral("0.1"));

        // Pinning (mergeMissing) a 0.2-only target into a 0.1 file raises the version in the same step.
        KblDocument pin;
        QVERIFY(pin.open(data("minimal-qwerty.kbl.json")));
        const QByteArray before = pin.bytes();
        ParseError e;
        JPtr other = parseValue(R"({"targets": {"xkb": {"symbolsName": "demo"}}})", &e);
        QCOMPARE(pin.mergeMissing(other, QStringLiteral("Pin defaults")), 1);
        QCOMPARE(pin.formatVersion(), QStringLiteral("0.2"));
        pin.undo();
        QCOMPARE(pin.bytes(), before);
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
        QCOMPARE(hw.formatVersion(), QStringLiteral("0.1"));
    }

    // The 0.3 target forms: lists of mixed items and maps are JSON fields, never rewritten as lists of strings.
    void targetForms03()
    {
        SchemaModel s;
        s.setVersion(QStringLiteral("0.3"));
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
        const QByteArray json = R"({"entries":[
          {"class":"diagnostic","severity":"error","kind":"kbl.schema","where":{"file":"a.kbl.json","path":"/hardware/layers/0/id"},"message":"m1"},
          {"class":"defaulted","severity":"accept","kind":"windowsDefault.dllName","where":{"path":"/targets/windows"},"message":"m2","detail":{"value":"x"}},
          {"class":"loss","severity":"warning","kind":"general.touchDropped","where":{"path":"DLL"},"message":"m3"},
          {"class":"diagnostic","severity":"error","kind":"kbl.json","where":{"file":"other.klc","line":4},"message":"m4"}]})";
        ReportModel r;
        QVERIFY(r.load(json, QStringLiteral("validate"), true, QStringLiteral("a.kbl.json")));
        QCOMPARE(r.errorCount(), 2);
        QCOMPARE(r.warningCount(), 1);
        QCOMPARE(r.defaultCount(), 1);
        QCOMPARE(r.lossCount(), 1);
        const auto &e = r.entries();
        QCOMPARE(e[0].pointer, QStringLiteral("/hardware/layers/0/id"));
        QCOMPARE(e[1].pointer, QStringLiteral("/targets/windows/dllName"));
        QVERIFY(e[2].pointer.isEmpty()); // a label, not a pointer
        QVERIFY(e[3].pointer.isEmpty()); // another file
        r.setFilter(QStringLiteral("problems"));
        QCOMPARE(r.rowCount(), 3);
        r.setFilter(QStringLiteral("defaults"));
        QCOMPARE(r.rowCount(), 1);
        QCOMPARE(r.data(r.index(0), ReportModel::DetailRole).toString(), QStringLiteral("{\"value\":\"x\"}"));
    }

    // Report format 1 (yakbd 0.1.0-preview.2, docs/report-file.md): pointers only in where.pointer.
    void reportFormat1()
    {
        const QByteArray json = R"({"format":1,"tool":{"name":"yakbd","version":"0.1.0-preview.2"},"command":"validate",
          "input":{"file":"x.kbl.json","format":"kbl.json"},"entries":[
          {"class":"defaulted","severity":"accept","kind":"windowsDefault.dllName","where":{"pointer":"/targets/windows/dllName","missing":true},"message":"m1","detail":{"value":"x"}},
          {"class":"loss","severity":"warning","kind":"windows.x","where":{"path":"/looks/like/a/pointer"},"message":"m2"},
          {"class":"diagnostic","severity":"error","kind":"kbl.schema","where":{"pointer":"/hardware/layers/0/bindings/a~1b"},"message":"m3"}]})";
        ReportModel r;
        QVERIFY(r.load(json, QStringLiteral("validate"), true, QStringLiteral("other-name.kbl.json")));
        QCOMPARE(r.toolVersion(), QStringLiteral("0.1.0-preview.2"));
        const auto &e = r.entries();
        QCOMPARE(e[0].pointer, QStringLiteral("/targets/windows/dllName"));
        QVERIFY(e[0].missing);
        QVERIFY(e[1].pointer.isEmpty()); // where.path never points into the document in format 1
        QCOMPARE(splitPointer(e[2].pointer).last(), QStringLiteral("a/b"));

        // A conversion report (input .klc): nothing points into the open document.
        const QByteArray klc = R"({"format":1,"input":{"file":"a.klc","format":"klc"},"entries":[
          {"class":"loss","severity":"accept","kind":"klc.impliedRows","where":{"path":"/hardware/layers/0","file":"a.klc","line":3},"message":"m"}]})";
        QVERIFY(r.load(klc, QStringLiteral("import"), true, QStringLiteral("a.kbl.json")));
        QVERIFY(r.entries()[0].pointer.isEmpty());
    }
};

QTEST_MAIN(TestDocument)
#include "tst_document.moc"
