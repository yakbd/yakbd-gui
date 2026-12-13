// The JSON tree keeps the file's bytes: untouched files round-trip exactly, and an edit changes only its lines.
#include "jsontext.h"
#include "jsontree.h"
#include "kbldocument.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTest>

using namespace kbl;

static QByteArray readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("cannot read %s", qPrintable(path));
    return f.readAll();
}

static QString dataDir()
{
    return qEnvironmentVariable("YAKBD_TESTDATA");
}

// Lines that differ between two texts (a naive line diff: enough for "only these lines changed").
static QStringList changedLines(const QByteArray &a, const QByteArray &b)
{
    const QList<QByteArray> la = a.split('\n'), lb = b.split('\n');
    int start = 0;
    while (start < la.size() && start < lb.size() && la[start] == lb[start])
        ++start;
    int ea = la.size() - 1, eb = lb.size() - 1;
    while (ea >= start && eb >= start && la[ea] == lb[eb]) {
        --ea;
        --eb;
    }
    QStringList out;
    for (int i = start; i <= ea; ++i)
        out << QStringLiteral("-") + QString::fromUtf8(la[i]);
    for (int i = start; i <= eb; ++i)
        out << QStringLiteral("+") + QString::fromUtf8(lb[i]);
    return out;
}

class TestJsonTree : public QObject
{
    Q_OBJECT
private slots:
    void roundTripExamples_data()
    {
        QTest::addColumn<QString>("file");
        const QStringList files = QDir(dataDir()).entryList({QStringLiteral("*.kbl.json")}, QDir::Files, QDir::Name);
        QVERIFY(files.size() >= 6);
        for (const QString &f : files)
            QTest::newRow(qPrintable(f)) << QDir(dataDir()).filePath(f);
    }
    void roundTripExamples()
    {
        QFETCH(QString, file);
        const QByteArray bytes = readFile(file);
        ParseError e;
        JDocument d = parseDocument(bytes, &e);
        QVERIFY2(d.root, qPrintable(e.message));
        QCOMPARE(serialize(d), bytes);
    }

    void roundTripOddFormatting()
    {
        const QByteArray in = "\xEF\xBB\xBF  {\"a\":1.50,  \"b\" : [ 1,2 ,3 ],\r\n\"c\":\"\\u00e9\\/x\", \"d\": {}}\r\n\r\n";
        ParseError e;
        JDocument d = parseDocument(in, &e);
        QVERIFY(d.root);
        QCOMPARE(serialize(d), in);
        QCOMPARE(d.newline, QByteArray("\r\n"));
        QCOMPARE(resolve(d.root, QStringLiteral("/c"))->str, QStringLiteral("\u00e9/x"));
    }

    void oneKeyEditIsOneLine()
    {
        KblDocument doc;
        QVERIFY(doc.open(QDir(dataDir()).filePath(QStringLiteral("minimal-qwerty.kbl.json"))));
        const QByteArray before = doc.bytes();
        doc.setBinding(0, QStringLiteral("KeyQ"), QStringLiteral("text"), QStringLiteral("\u00e6"));
        const QStringList diff = changedLines(before, doc.bytes());
        QCOMPARE(diff.size(), 2);
        QVERIFY(diff[0].contains(QStringLiteral("\"KeyQ\": \"q\"")));
        QVERIFY(diff[1].contains(QStringLiteral("\"KeyQ\": \"\u00e6\"")));
        doc.undo();
        QCOMPARE(doc.bytes(), before);
        QVERIFY(!doc.dirty());
        doc.redo();
        QVERIFY(doc.dirty());
        QCOMPARE(changedLines(before, doc.bytes()).size(), 2);
    }

    void insertKeepsStyle()
    {
        KblDocument doc;
        QVERIFY(doc.open(QDir(dataDir()).filePath(QStringLiteral("minimal-qwerty.kbl.json"))));
        const QByteArray before = doc.bytes();
        // A new binding is appended to the layer's bindings in the file's style.
        doc.setBinding(0, QStringLiteral("Backquote"), QStringLiteral("text"), QStringLiteral("`"));
        QStringList diff = changedLines(before, doc.bytes());
        QCOMPARE(diff.size(), 3); // the last binding gains a comma, plus the new line
        QVERIFY(diff.last().startsWith(QStringLiteral("+          \"Backquote\": \"`\"")));
        doc.undo();
        QCOMPARE(doc.bytes(), before);

        // A value under a path that does not exist yet is written as new objects in the 2-space style.
        doc.setValueAt(QStringLiteral("/targets/windows/install/enableForUser"), true);
        diff = changedLines(before, doc.bytes());
        QVERIFY2(diff.join(QLatin1Char('\n')).contains(QStringLiteral("+      \"install\": {\n+        \"enableForUser\": true")),
                 qPrintable(diff.join(QLatin1Char('\n'))));
        doc.undo();
        QCOMPARE(doc.bytes(), before);
        // Inside an output the file does not add, nothing is written: only adding the output adds it.
        doc.setValueAt(QStringLiteral("/targets/klc/msklcEditorCompatible"), true);
        QCOMPARE(doc.bytes(), before);
        QVERIFY(doc.addTarget(QStringLiteral("klc")));
        diff = changedLines(before, doc.bytes());
        QVERIFY2(diff.join(QLatin1Char('\n')).contains(QStringLiteral("+    \"klc\": {}")), qPrintable(diff.join(QLatin1Char('\n'))));
        doc.undo();
        QCOMPARE(doc.bytes(), before);
    }

    void compactFileStaysCompact()
    {
        KblDocument doc;
        QVERIFY(doc.open(QDir(dataDir()).filePath(QStringLiteral("dll-import-shape.kbl.json"))));
        const QByteArray before = doc.bytes();
        doc.setBinding(0, QStringLiteral("KeyA"), QStringLiteral("text"), QStringLiteral("x"));
        QStringList diff = changedLines(before, doc.bytes());
        QCOMPARE(diff.size(), 2);
        QVERIFY(diff[1].contains(QStringLiteral("\"bindings\": { \"KeyA\": \"x\", \"KeyB\": \"b\" }")));
        doc.setBinding(0, QStringLiteral("KeyC"), QStringLiteral("text"), QStringLiteral("c"));
        diff = changedLines(before, doc.bytes());
        QCOMPARE(diff.size(), 2);
        QVERIFY(diff[1].contains(QStringLiteral("{ \"KeyA\": \"x\", \"KeyB\": \"b\", \"KeyC\": \"c\" }")));
        doc.undo();
        doc.undo();
        QCOMPARE(doc.bytes(), before);
    }

    void removeAndUndoRestoresBytes()
    {
        KblDocument doc;
        QVERIFY(doc.open(QDir(dataDir()).filePath(QStringLiteral("latin-altgr-deadkeys.kbl.json"))));
        const QByteArray before = doc.bytes();
        const QStringList ids = doc.deadKeyIds();
        QVERIFY(!ids.isEmpty());
        doc.removeDeadKey(ids.first());
        QVERIFY(doc.bytes() != before);
        QVERIFY(!doc.exists(QStringLiteral("/deadKeys/") + ids.first()));
        doc.undo();
        QCOMPARE(doc.bytes(), before);
    }

    void savedEditsRoundTrip()
    {
        // After an edit the written file parses again, and an unchanged re-save is byte-identical.
        KblDocument doc;
        QVERIFY(doc.open(QDir(dataDir()).filePath(QStringLiteral("windows-features.kbl.json"))));
        doc.setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Edited \"name\" \u2028 \x01"));
        const QByteArray out = doc.bytes();
        ParseError e;
        JDocument d = parseDocument(out, &e);
        QVERIFY2(d.root, qPrintable(e.message));
        QCOMPARE(resolve(d.root, QStringLiteral("/metadata/name"))->str, QStringLiteral("Edited \"name\" \u2028 \x01"));
        QVERIFY(out.contains("\"Edited \\\"name\\\" \\u2028 \\u0001\""));
        QCOMPARE(serialize(d), out);
    }

    void pointers()
    {
        QCOMPARE(escapePointerToken(QStringLiteral("a/b~c")), QStringLiteral("a~1b~0c"));
        QCOMPARE(splitPointer(QStringLiteral("/a~1b~0c/0")), (QStringList{QStringLiteral("a/b~c"), QStringLiteral("0")}));
        JPtr v = parseValue("{\"a/b\": [10, {\"~\": true}]}", nullptr);
        QCOMPARE(resolve(v, QStringLiteral("/a~1b/0"))->number, 10.0);
        QVERIFY(resolve(v, QStringLiteral("/a~1b/1/~0"))->boolean);
        QVERIFY(!resolve(v, QStringLiteral("/a~1b/01")));
        QVERIFY(!resolve(v, QStringLiteral("a")));
        QCOMPARE(resolve(v, QString()), v);
    }

    void errors_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<int>("line");
        QTest::addColumn<int>("column");
        QTest::newRow("eof") << QByteArray("{\n  \"a\": ") << 2 << 8;
        QTest::newRow("comma") << QByteArray("{\"a\": 1,}") << 1 << 9;
        QTest::newRow("control") << QByteArray("{\"a\": \"x\ty\"}") << 1 << 9;
        QTest::newRow("bad utf8") << QByteArray("{\"a\": \"\xff\"}") << 1 << 7;
        QTest::newRow("trailing") << QByteArray("{} x") << 1 << 4;
    }
    void errors()
    {
        QFETCH(QByteArray, text);
        QFETCH(int, line);
        QFETCH(int, column);
        ParseError e;
        QVERIFY(!parseDocument(text, &e).root);
        QCOMPARE(e.line, line);
        QCOMPARE(e.column, column);
        QVERIFY(!e.message.isEmpty());
    }

    void stringEscapes()
    {
        QCOMPARE(quoteString(QStringLiteral("a\"\\\n\x1b")), QByteArray("\"a\\\"\\\\\\n\\u001b\""));
        QCOMPARE(quoteString(QString::fromUtf16(u"\U0001F600")), QByteArray("\"\xF0\x9F\x98\x80\""));
        QCOMPARE(quoteString(QString(QChar(0xD800))), QByteArray("\"\\ud800\""));
        JPtr s = parseValue("\"\\ud83d\\ude00\"", nullptr);
        QCOMPARE(s->str, QString::fromUtf16(u"\U0001F600"));
    }

    // The JSON page's addresses: a JSON Pointer with or without the leading "/", or dotted; existing members win.
    void addresses_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<QString>("pointer");
        QTest::newRow("empty is the whole file") << "" << "";
        QTest::newRow("slash is the whole file") << "/" << "";
        QTest::newRow("dot is the whole file") << " . " << "";
        QTest::newRow("pointer") << "/hardware/layers/0" << "/hardware/layers/0";
        QTest::newRow("pointer, a key with a dot") << "/a.b/c" << "/a.b/c";
        QTest::newRow("pointer without the slash") << "hardware/layers/0" << "/hardware/layers/0";
        QTest::newRow("dotted") << "hardware.layers.0" << "/hardware/layers/0";
        QTest::newRow("dotted, white space around") << "  targets.windows.strings " << "/targets/windows/strings";
        QTest::newRow("mixed separators") << "hardware/layers.1" << "/hardware/layers/1";
        QTest::newRow("trailing separator") << "hardware.layers." << "/hardware/layers";
        QTest::newRow("existing key with a dot wins") << "a.b.c" << "/a.b/c";
        QTest::newRow("existing key with a slash") << "s/t.u" << "/s~1t/u";
        QTest::newRow("existing key with a slash, escaped") << "s~1t.u" << "/s~1t/u";
        QTest::newRow("a key a that has no b goes to a.b") << "a.x" << "/a/x";
        QTest::newRow("new parts split at every separator") << "targets.windows.new/part.x" << "/targets/windows/new/part/x";
        QTest::newRow("new part with an escape") << "targets.n~1m" << "/targets/n~1m";
        QTest::newRow("index past the end is a new part") << "hardware.layers.7" << "/hardware/layers/7";
        QTest::newRow("tilde key") << "t~0k" << "/t~0k";
    }

    void addresses()
    {
        QFETCH(QString, address);
        QFETCH(QString, pointer);
        const JPtr root = parseValue(R"({"hardware": {"layers": [{"id": "base"}, {"id": "shift"}]},
            "targets": {"windows": {"strings": {}}}, "a": {"x0": 1}, "a.b": {"c": 2}, "s/t": {"u": 3}, "t~k": 4})",
                                     nullptr);
        QVERIFY(root);
        QCOMPARE(jsontext::addressToPointer(root, address), pointer);
    }

    // The field shows dotted addresses; a part with ".", "/" or "~" keeps the JSON Pointer; both forms round-trip.
    void canonicalAddresses()
    {
        const JPtr root = parseValue(R"({"hardware": {"layers": [{"id": "base"}]}, "a": {"b": 1}, "a.b": 2,
            "s/t": 3, "": 4})", nullptr);
        QCOMPARE(jsontext::pointerToAddress(root, QString()), QString());
        QCOMPARE(jsontext::pointerToAddress(root, QStringLiteral("/hardware/layers/0/id")),
                 QStringLiteral("hardware.layers.0.id"));
        QCOMPARE(jsontext::pointerToAddress(root, QStringLiteral("/a.b")), QStringLiteral("/a.b"));
        QCOMPARE(jsontext::pointerToAddress(root, QStringLiteral("/s~1t")), QStringLiteral("/s~1t"));
        QCOMPARE(jsontext::pointerToAddress(root, QStringLiteral("/")), QString());
        // "a.b" exists, so the dotted form of /a/b would lead there: the pointer stays.
        QCOMPARE(jsontext::pointerToAddress(root, QStringLiteral("/a/b")), QStringLiteral("/a/b"));
        for (const QString &p : {QStringLiteral("/hardware/layers/0"), QStringLiteral("/a.b"), QStringLiteral("/s~1t"),
                                 QStringLiteral("/a/b"), QStringLiteral("/new/thing")})
            QCOMPARE(jsontext::addressToPointer(root, jsontext::pointerToAddress(root, p)), p);
    }

    // Indentation is not text: stripped lines plus depths give the canonical text back, for every test file.
    void indentation()
    {
        QCOMPARE(jsontext::stripIndent(QStringLiteral("{\r\n  \"a\": [\n\t1\n  ]\n}")),
                 QStringLiteral("{\n\"a\": [\n1\n]\n}"));
        QCOMPARE(jsontext::lineDepths({QStringLiteral("{"), QStringLiteral("\"a\": \"{[\","), QStringLiteral("\"b\": ["),
                                       QStringLiteral("1"), QStringLiteral("],"), QStringLiteral("\"c\": {}"),
                                       QStringLiteral("}")}),
                 QList<int>({0, 1, 1, 2, 1, 1, 0}));
        // Unbalanced while typing: never below 0; an unclosed string ends with its line.
        QCOMPARE(jsontext::lineDepths({QStringLiteral("]"), QStringLiteral("}"), QStringLiteral("\"x"),
                                       QStringLiteral("[")}),
                 QList<int>({0, 0, 0, 0}));
        QCOMPARE(jsontext::lineDepths({QStringLiteral("\"a\\\"[\": ["), QStringLiteral("1")}), QList<int>({0, 1}));
        const QStringList files = QDir(dataDir()).entryList({QStringLiteral("*.kbl.json")});
        QVERIFY(!files.isEmpty());
        for (const QString &f : files) {
            KblDocument doc;
            QVERIFY(doc.open(QDir(dataDir()).filePath(f)));
            const QString text = doc.jsonAt(QString());
            QCOMPARE(jsontext::indent(jsontext::stripIndent(text)), text);
        }
    }

    // Enter adds a comma after a complete member or element that has none, unless a closing bracket or the end follows.
    void commaOnEnter_data()
    {
        QTest::addColumn<QString>("text"); // | marks the cursor
        QTest::addColumn<int>("comma");    // where the comma goes (in the text without |), -1 none
        QTest::newRow("after a string value") << "{\n\"a\": \"x\"|\n\"b\": 1\n}" << 10;
        QTest::newRow("after a number") << "{\n\"a\": 12|\n\"b\": 1\n}" << 9;
        QTest::newRow("after a negative exponent") << "[\n-1.5e-3|\n2\n]" << 9;
        QTest::newRow("after true") << "[\ntrue|\n2\n]" << 6;
        QTest::newRow("after false") << "[\nfalse|\n2\n]" << 7;
        QTest::newRow("after null") << "[\nnull|\n2\n]" << 6;
        QTest::newRow("after }") << "[\n{\n\"a\": 1\n}|\n{}\n]" << 12;
        QTest::newRow("after ]") << "{\n\"a\": [\n]|\n\"b\": 1\n}" << 10;
        QTest::newRow("trailing spaces: comma after the value") << "[\n1  |\n2\n]" << 3;
        QTest::newRow("last before }") << "{\n\"a\": 1|\n}" << -1;
        QTest::newRow("last before ] on a later line") << "[\n1|\n\n  ]" << -1;
        QTest::newRow("has a comma") << "[\n1,|\n2\n]" << -1;
        QTest::newRow("comma on the next line") << "[\n1|\n, 2\n]" << -1;
        QTest::newRow("end of text") << "[\n1|" << -1;
        QTest::newRow("root value") << "\"x\"|\n" << -1;
        QTest::newRow("after {") << "{|\n\"a\": 1\n}" << -1;
        QTest::newRow("after [") << "[|\n1\n]" << -1;
        QTest::newRow("after a key") << "{\n\"a\"|\n: 1\n}" << -1;
        QTest::newRow("after a colon") << "{\n\"a\":|\n1\n}" << -1;
        QTest::newRow("mid-line") << "[\n1|2\n3\n]" << -1;
        QTest::newRow("mid-line before a comma") << "[\n1|,\n2\n]" << -1;
        QTest::newRow("inside a string") << "[\n\"ab|\n2\n]" << -1;
        QTest::newRow("inside a string with an escaped quote") << "[\n\"a\\\"|b\"\n2\n]" << -1;
        QTest::newRow("brackets inside a string do not count") << "[\n\"]\"|\n2\n]" << 5;
        QTest::newRow("empty line") << "[\n1\n|\n2\n]" << -1;
        QTest::newRow("start of a line") << "[\n1\n|2\n]" << -1;
        QTest::newRow("not a value word") << "[\ntrux|\n2\n]" << -1;
        QTest::newRow("non-ASCII string") << "[\n\"æøå😀\"|\n2\n]" << 9;
    }

    void commaOnEnter()
    {
        QFETCH(QString, text);
        QFETCH(int, comma);
        const int pos = int(text.indexOf(QLatin1Char('|')));
        text.remove(pos, 1);
        QCOMPARE(jsontext::commaOnEnter(text, pos), comma);
    }

    // Pending changes: by member/element when the text parses, a line diff when it does not.
    void pendingChanges()
    {
        using C = jsontext::Changes;
        const QString orig = QStringLiteral("{\n  \"a\": 1,\n  \"b\": [\n    \"x\",\n    \"y\"\n  ],\n  \"c\": {\n"
                                            "    \"d\": true\n  },\n  \"e\": \"æ\"\n}");
        auto edit = [&](const QString &e) { return jsontext::changes(orig, jsontext::stripIndent(e)); };
        // Unchanged (also with other white space): nothing.
        QVERIFY(edit(orig).isEmpty());
        QVERIFY(edit(QStringLiteral("{\"a\":1,\"b\":[\"x\",\"y\"],\"c\":{\"d\":true},\"e\":\"æ\"}")).isEmpty());
        // A changed value: its line is Changed, with the old value.
        C c = edit(QStringLiteral("{\n\"a\": 2,\n\"b\": [\n\"x\",\n\"y\"\n],\n\"c\": {\n\"d\": true\n},\n\"e\": \"ø\"\n}"));
        QVERIFY(c.byValue);
        QCOMPARE(c.marks, QList<C::Mark>({C::Same, C::Changed, C::Same, C::Same, C::Same, C::Same, C::Same, C::Same,
                                          C::Same, C::Changed, C::Same}));
        QCOMPARE(c.was.value(1), QStringLiteral("1"));
        QCOMPARE(c.was.value(9), QStringLiteral("\"æ\""));
        QVERIFY(c.removed.isEmpty());
        // An added member (green), a removed one (ghost lines before the next member that is still there).
        c = edit(QStringLiteral("{\n\"a\": 1,\n\"n\": 5,\n\"c\": {\n\"d\": true\n},\n\"e\": \"æ\"\n}"));
        QCOMPARE(c.marks.value(2), C::Added);
        QCOMPARE(c.removed.keys(), QList<int>({3}));
        QCOMPARE(c.removed.value(3), QStringList({QStringLiteral("  \"b\": ["), QStringLiteral("    \"x\","),
                                                  QStringLiteral("    \"y\""), QStringLiteral("  ],")}));
        // The last member removed: ghosts before the closing bracket.
        c = edit(QStringLiteral("{\n\"a\": 1,\n\"b\": [\n\"x\",\n\"y\"\n],\n\"c\": {\n\"d\": true\n}\n}"));
        QCOMPARE(c.removed.keys(), QList<int>({9}));
        QCOMPARE(c.removed.value(9), QStringList({QStringLiteral("  \"e\": \"æ\"")}));
        // Arrays by LCS: an element inserted at the front is one Added line, the others stay.
        c = edit(QStringLiteral("{\n\"a\": 1,\n\"b\": [\n\"w\",\n\"x\",\n\"y\"\n],\n\"c\": {\n\"d\": true\n},\n\"e\": \"æ\"\n}"));
        QCOMPARE(c.marks.count(C::Added), 1);
        QCOMPARE(c.marks.value(3), C::Added);
        QCOMPARE(c.marks.count(C::Changed), 0);
        // An element removed from the middle: a ghost before the next element.
        c = edit(QStringLiteral("{\n\"a\": 1,\n\"b\": [\n\"y\"\n],\n\"c\": {\n\"d\": true\n},\n\"e\": \"æ\"\n}"));
        QCOMPARE(c.removed.value(3), QStringList({QStringLiteral("    \"x\",")}));
        // A change inside a nested object marks only that line.
        c = edit(QStringLiteral("{\n\"a\": 1,\n\"b\": [\n\"x\",\n\"y\"\n],\n\"c\": {\n\"d\": false\n},\n\"e\": \"æ\"\n}"));
        QCOMPARE(c.marks.count(C::Same), 10);
        QCOMPARE(c.marks.value(7), C::Changed);
        // Text that does not parse: a line diff.
        c = edit(QStringLiteral("{\n\"a\": 1,\n\"b\": [\n\"x\",\n\"z\"\n],\n\"c\": {\n\"d\": true\n},\n\"e\": \"æ\"\n"));
        QVERIFY(!c.byValue);
        QCOMPARE(c.marks.value(4), C::Added);
        QCOMPARE(c.removed.value(5), QStringList({QStringLiteral("    \"y\"")}));
        QCOMPARE(c.removed.value(11), QStringList({QStringLiteral("}")}));
        // Nothing there yet: every line is new.
        c = jsontext::changes(QString(), QStringLiteral("{\n\"a\": 1\n}"));
        QCOMPARE(c.marks, QList<C::Mark>({C::Added, C::Added, C::Added}));
        // Inline arrays: a removed element that shares a line marks the line Changed.
        c = jsontext::changes(QStringLiteral("{\n  \"k\": [1, 2]\n}"), QStringLiteral("{\n\"k\": [1]\n}"));
        QCOMPARE(c.marks.value(1), C::Changed);
        QVERIFY(c.removed.isEmpty());
    }

    // Fast on a whole file: the diff of a 2,000-line text with an edit in the middle.
    void pendingChangesSpeed()
    {
        QString orig = QStringLiteral("{\n  \"m\": [\n");
        for (int i = 0; i < 700; ++i)
            orig += QStringLiteral("    {\n      \"k\": %1\n    },\n").arg(i);
        orig += QStringLiteral("    1\n  ]\n}");
        QString edited = jsontext::stripIndent(orig);
        edited.replace(QStringLiteral("\"k\": 350\n"), QStringLiteral("\"k\": 351\n"));
        QElapsedTimer t;
        t.start();
        const jsontext::Changes c = jsontext::changes(orig, edited);
        const qint64 byValue = t.elapsed();
        QCOMPARE(c.marks.count(jsontext::Changes::Changed), 1);
        t.restart();
        const jsontext::Changes l = jsontext::changes(orig, edited + QStringLiteral(" oops"));
        const qint64 byLine = t.elapsed();
        QVERIFY(!l.byValue);
        qInfo("2,100 lines: by value %lld ms, by line %lld ms", byValue, byLine);
        QVERIFY(byValue < 50 && byLine < 50);
    }
};

QTEST_GUILESS_MAIN(TestJsonTree)
#include "tst_jsontree.moc"
