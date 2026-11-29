// The touch key panel in the real main window: every member of a key, the long-press and multi-tap lists, flicks, the
// place buttons (the keyboard's way to move, add and remove keys) and the row height are one undo step each; the
// note says when a key is shared, implied or missing; the keyboard alone reaches the long-press list. Undo gives back
// the file byte for byte. Asserts against the document, never against copied facts.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/mainwindow.h"
#include "ui/pages/touchkeypanel.h"
#include "ui/pages/touchpage.h"
#include "ui/views/touchdeckview.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include <functional>

using namespace kbl;

class TestTouchKey : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;
    QByteArray original;

    static QString data(const char *name)
    {
        return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
    }
    TouchPage *page() const { return qobject_cast<TouchPage *>(win->pageIfCreated(QStringLiteral("touch"))); }
    TouchDeckView *deck() const { return win->findChild<TouchDeckView *>(QStringLiteral("touchView")); }
    TouchKeyPanel *panel() const { return win->findChild<TouchKeyPanel *>(QStringLiteral("touchKeyPanel")); }
    template<typename T> T *find(const QString &name) const
    {
        T *w = panel()->findChild<T *>(name);
        if (!w)
            qWarning("no %s", qPrintable(name));
        return w;
    }
    QStringList row(int set, int layer, int r) const
    {
        const QString p = QStringLiteral("/touch/%1/layers/%2/rows/%3").arg(set).arg(layer).arg(r);
        QStringList out;
        for (int i = 0; i < doc->countAt(p); ++i)
            out << doc->valueAt(p + QStringLiteral("/%1").arg(i)).toString();
        return out;
    }
    QStringList list(const QString &key, const char *member) const
    {
        return doc->touchKey(key).value(QLatin1String(member)).toStringList();
    }
    // Runs one edit and checks that it added exactly one undo step.
    bool oneStep(const std::function<void()> &edit) const
    {
        const int before = doc->undoStack()->count();
        edit();
        const int after = doc->undoStack()->count();
        if (after != before + 1)
            qWarning("undo steps %d -> %d", before, after);
        return after == before + 1;
    }
    // QTest types ASCII only; other characters go in as the user's input would (the field counts as modified).
    static void keys(QLineEdit *f, const QString &text)
    {
        bool ascii = true;
        for (QChar c : text)
            ascii = ascii && c.unicode() < 0x7f;
        if (ascii)
            QTest::keyClicks(f, text);
        else
            f->insert(text);
    }
    static void type(QLineEdit *f, const QString &text)
    {
        f->setFocus(Qt::OtherFocusReason);
        f->selectAll();
        if (text.isEmpty())
            QTest::keyClick(f, Qt::Key_Backspace);
        else
            keys(f, text);
        QTest::keyClick(f, Qt::Key_Return);
    }
    static void choose(QComboBox *c, const QString &value)
    {
        const int i = c->findData(value);
        QVERIFY2(i >= 0, qPrintable(value));
        c->setCurrentIndex(i);
        emit c->activated(i);
    }
    void click(const QString &name) const
    {
        auto *b = find<QAbstractButton>(name);
        QVERIFY(b && b->isEnabled());
        // Near the leading edge: a check box or radio button takes clicks on its indicator and text only.
        QTest::mouseClick(b, Qt::LeftButton, {}, QPoint(qMin(8, b->width() / 2), b->height() / 2));
    }

private slots:
    void initTestCase()
    {
        qApp->setQuitOnLastWindowClosed(false);
        AppSettings::setPersistent(false);
        settings = new AppSettings(this);
        settings->setStyleName(qApp->style()->name());
        settings->apply();
        doc = new KblDocument(this);
        report = new ReportModel(this);
        schema = new SchemaModel(this);
        cli = new Cli(doc, report, settings, this);
        win = new MainWindow(doc, report, schema, cli, settings);
        win->resize(1200, 800);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QFile in(data("touch-onscreen-targets.kbl.json"));
        QVERIFY(in.open(QIODevice::ReadOnly));
        original = in.readAll();
    }

    void init()
    {
        QVERIFY(win->openPath(data("touch-onscreen-targets.kbl.json")));
        QVERIFY(win->showPage(QStringLiteral("touch")));
        QVERIFY(page() && deck() && panel());
    }

    void cleanup()
    {
        while (doc->canUndo())
            doc->undo();
        QCOMPARE(doc->bytes(), original);
    }

    void cleanupTestCase() { delete win; }

    // Enter on a key goes to the panel, Tab reaches the long-press list, typing adds a choice (one undo step); the
    // edited layout saves and reopens with it.
    void touchKeyKeyboardOnly()
    {
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/1/0"));
        QTRY_VERIFY(deck()->hasFocus());
        QCOMPARE(panel()->keyId(), QStringLiteral("a"));
        QTest::keyClick(deck(), Qt::Key_Return);
        auto *place = find<QComboBox>(QStringLiteral("touchPlaceKey"));
        QVERIFY(place->hasFocus() || place->lineEdit()->hasFocus());
        const auto focusedIn = [](const QString &name) {
            for (QWidget *w = QApplication::focusWidget(); w; w = w->parentWidget())
                if (w->objectName() == name)
                    return true;
            return false;
        };
        for (int i = 0; i < 80 && !focusedIn(QStringLiteral("longPressKeyIdsAdd")); ++i)
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QVERIFY2(focusedIn(QStringLiteral("longPressKeyIdsAdd")), "Tab does not reach the long-press field");
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Minus);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        const QStringList want{QStringLiteral("aRing"), QStringLiteral("aeLig"), QStringLiteral("-")};
        QCOMPARE(list(QStringLiteral("a"), "longPress"), want);
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/-/output")).toString(), QStringLiteral("-")); // a character names a key that types it
        QCOMPARE(doc->undoText(), QStringLiteral("Long press of a"));
        QTemporaryDir tmp;
        const QString out = tmp.filePath(QStringLiteral("edited.kbl.json"));
        QVERIFY(doc->saveAs(out));
        KblDocument again;
        QVERIFY(again.open(out));
        QCOMPARE(again.touchKey(QStringLiteral("a")).value(QStringLiteral("longPress")).toStringList(), want);
    }

    void sharedImpliedAndMissingNotes()
    {
        auto *note = find<QLabel>(QStringLiteral("touchKeyNote"));
        // bksp stands in every layer of set 0.
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/2/9"));
        QCOMPARE(panel()->keyId(), QStringLiteral("bksp"));
        const int uses = doc->touchKey(QStringLiteral("bksp")).value(QStringLiteral("uses")).toInt();
        QVERIFY(uses > 1);
        QVERIFY(note->isVisibleTo(panel()));
        QVERIFY(note->text().contains(QString::number(uses)));
        // A letter is implied: its first change writes its definition (one step).
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/0/2"));
        QCOMPARE(panel()->keyId(), QStringLiteral("e"));
        QVERIFY(doc->touchKey(QStringLiteral("e")).value(QStringLiteral("implied")).toBool());
        QVERIFY(note->text().contains(QStringLiteral("Implied")));
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("touchHint")), QStringLiteral("é")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/e/hint")).toString(), QStringLiteral("é"));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/e/output")).toString(), QStringLiteral("e"));
        QVERIFY(!doc->touchKey(QStringLiteral("e")).value(QStringLiteral("implied")).toBool());
        QVERIFY(note->text().contains(QString::number(doc->touchKey(QStringLiteral("e")).value(QStringLiteral("uses")).toInt())));
        // The place field takes what is typed, not a longer id starting with it (enter, here).
        auto *place = find<QComboBox>(QStringLiteral("touchPlaceKey"));
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/0/0"));
        QVERIFY(oneStep([&] {
            place->setFocus();
            place->lineEdit()->selectAll();
            QTest::keyClicks(place->lineEdit(), QStringLiteral("e"));
            QTest::keyClick(place->lineEdit(), Qt::Key_Return);
        }));
        QCOMPARE(row(0, 0, 0).value(0), QStringLiteral("e"));
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/0/2"));
        // An id no key has, put at a place by the place field.
        QVERIFY(oneStep([&] {
            place->setFocus();
            place->lineEdit()->selectAll();
            QTest::keyClicks(place->lineEdit(), QStringLiteral("nokey"));
            QTest::keyClick(place->lineEdit(), Qt::Key_Return);
        }));
        QCOMPARE(row(0, 0, 0).value(2), QStringLiteral("nokey"));
        QCOMPARE(panel()->keyId(), QStringLiteral("nokey"));
        QVERIFY(!doc->touchKey(QStringLiteral("nokey")).value(QStringLiteral("exists")).toBool());
        QVERIFY(note->text().contains(QStringLiteral("No key")));
        // A key opened by id has no place and no row in the panel.
        win->navigate(QStringLiteral("/keys/globe"));
        QCOMPARE(panel()->keyId(), QStringLiteral("globe"));
        QVERIFY(!find<QWidget>(QStringLiteral("touchPlaceKey"))->isVisibleTo(panel()));
        QVERIFY(!find<QWidget>(QStringLiteral("touchRowHeight"))->isVisibleTo(panel()));
        QVERIFY(find<QPushButton>(QStringLiteral("touchKeyBack"))->isVisibleTo(panel()));
    }

    void keyMembersOneStepEach()
    {
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/1/0"));
        QCOMPARE(panel()->keyId(), QStringLiteral("a"));
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("touchOutput")), QStringLiteral("ä")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/output")).toString(), QStringLiteral("ä"));
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("touchHint")), QStringLiteral("æ")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/hint")).toString(), QStringLiteral("æ"));
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("touchWidth")), QStringLiteral("1.5")); }));
        QCOMPARE(doc->typeAt(QStringLiteral("/keys/a/width")), QStringLiteral("number"));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/width")).toDouble(), 1.5);
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("touchWidth")), QString()); }));
        QVERIFY(!doc->exists(QStringLiteral("/keys/a/width")));
        // Out of range: nothing written, the field shows the key again.
        const int steps = doc->undoStack()->count();
        type(find<QLineEdit>(QStringLiteral("touchWidth")), QStringLiteral("0"));
        QCOMPARE(doc->undoStack()->count(), steps);
        QCOMPARE(find<QLineEdit>(QStringLiteral("touchWidth"))->text(), QString());

        QVERIFY(oneStep([&] { choose(find<QComboBox>(QStringLiteral("touchDeadKey")), QStringLiteral("acute")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/deadKey")).toString(), QStringLiteral("acute"));
        QVERIFY(!doc->exists(QStringLiteral("/keys/a/output"))); // a dead key replaces the output
        QVERIFY(oneStep([&] { choose(find<QComboBox>(QStringLiteral("touchFunction")), QStringLiteral("tab")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/function")).toString(), QStringLiteral("tab"));
        QVERIFY(oneStep([&] { choose(find<QComboBox>(QStringLiteral("touchLayerSwitch")), QStringLiteral("symbols")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/layerId")).toString(), QStringLiteral("symbols"));
        QVERIFY(oneStep([&] { choose(find<QComboBox>(QStringLiteral("touchLayerSwitch")), QString()); }));
        QVERIFY(!doc->exists(QStringLiteral("/keys/a/layerId")));
        QVERIFY(oneStep([&] { click(QStringLiteral("touchStretch")); }));
        QCOMPARE(doc->typeAt(QStringLiteral("/keys/a/stretch")), QStringLiteral("boolean"));
        QVERIFY(oneStep([&] { click(QStringLiteral("touchGap")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/gap")), QVariant(true));
        QVERIFY(!doc->exists(QStringLiteral("/keys/a/longPressKeyIds"))); // a gap holds nothing else
        QVERIFY(!find<QLineEdit>(QStringLiteral("touchOutput"))->isEnabled());
        QVERIFY(!find<QComboBox>(QStringLiteral("touchFunction"))->isEnabled());
    }

    // Text typed and not yet committed goes to the key it was typed for when the selection moves on.
    void pendingTextGoesToItsKey()
    {
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/1/0"));
        auto *output = find<QLineEdit>(QStringLiteral("touchOutput"));
        output->setFocus();
        output->selectAll();
        keys(output, QStringLiteral("à"));
        QVERIFY(oneStep([&] { page()->selectPlace(1, 1); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/output")).toString(), QStringLiteral("à"));
        QCOMPARE(panel()->keyId(), QStringLiteral("s"));
        QCOMPARE(output->text(), QStringLiteral("s"));
    }

    void longPressAndMultiTap()
    {
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/1/0"));
        const QString a = QStringLiteral("a");
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("longPressKeyIdsAdd")), QStringLiteral("x")); }));
        QCOMPARE(list(a, "longPress"), (QStringList{QStringLiteral("aRing"), QStringLiteral("aeLig"), QStringLiteral("x")}));
        QVERIFY(oneStep([&] { click(QStringLiteral("longPressKeyIdsUp2")); }));
        QCOMPARE(list(a, "longPress"), (QStringList{QStringLiteral("aRing"), QStringLiteral("x"), QStringLiteral("aeLig")}));
        QCOMPARE(QApplication::focusWidget()->objectName(), QStringLiteral("longPressKeyIdsUp1")); // focus follows the entry
        QVERIFY(oneStep([&] { click(QStringLiteral("longPressKeyIdsDown0")); }));
        QCOMPARE(list(a, "longPress"), (QStringList{QStringLiteral("x"), QStringLiteral("aRing"), QStringLiteral("aeLig")}));
        QVERIFY(oneStep([&] {
            click(QStringLiteral("longPressKeyIdsDefault0"));
            click(QStringLiteral("longPressKeyIdsDefault0")); // the default again: no change, still checked
        }));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/a/longPressDefaultKeyId")).toString(), QStringLiteral("x"));
        QVERIFY(find<QRadioButton>(QStringLiteral("longPressKeyIdsDefault0"))->isChecked());
        QVERIFY(!find<QRadioButton>(QStringLiteral("longPressKeyIdsDefault1"))->isChecked());
        QVERIFY(oneStep([&] { click(QStringLiteral("longPressNoDefault")); }));
        QVERIFY(!doc->exists(QStringLiteral("/keys/a/longPressDefaultKeyId")));
        QVERIFY(!find<QPushButton>(QStringLiteral("longPressNoDefault"))->isVisibleTo(panel()));
        QVERIFY(oneStep([&] { click(QStringLiteral("longPressKeyIdsRemove0")); }));
        QCOMPARE(list(a, "longPress"), (QStringList{QStringLiteral("aRing"), QStringLiteral("aeLig")}));
        // The key itself cannot be its own choice.
        auto *add = find<QLineEdit>(QStringLiteral("longPressKeyIdsAdd"));
        add->setText(a);
        QVERIFY(!find<QPushButton>(QStringLiteral("longPressKeyIdsAddButton"))->isEnabled());
        add->clear();
        // Edit opens the entry's key; the place stays selected and Back returns to it.
        click(QStringLiteral("longPressKeyIdsEdit0"));
        QCOMPARE(page()->openedKey(), QStringLiteral("aRing"));
        QCOMPARE(panel()->keyId(), QStringLiteral("aRing"));
        QCOMPARE(page()->selectedRow(), 1);
        click(QStringLiteral("touchKeyBack"));
        QCOMPARE(panel()->keyId(), a);

        // Multi-tap of shift (row 3, first key).
        page()->selectPlace(2, 0);
        QCOMPARE(panel()->keyId(), QStringLiteral("shift"));
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("multiTapKeyIdsAdd")), QStringLiteral("q")); }));
        QCOMPARE(list(QStringLiteral("shift"), "multiTap"), (QStringList{QStringLiteral("capsLock"), QStringLiteral("q")}));
        QVERIFY(oneStep([&] { click(QStringLiteral("multiTapKeyIdsRemove0")); }));
        QVERIFY(oneStep([&] { click(QStringLiteral("multiTapKeyIdsRemove0")); }));
        QVERIFY(!doc->exists(QStringLiteral("/keys/shift/multiTapKeyIds")));
        QCOMPARE(QApplication::focusWidget()->objectName(), QStringLiteral("multiTapKeyIdsAdd"));
    }

    void flicks()
    {
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/0/2"));
        QCOMPARE(panel()->keyId(), QStringLiteral("e"));
        QVERIFY(!find<QPushButton>(QStringLiteral("touchFlickAdd"))->isEnabled());
        QVERIFY(oneStep([&] {
            find<QLineEdit>(QStringLiteral("touchFlickDirections"))->setText(QStringLiteral("ne"));
            type(find<QLineEdit>(QStringLiteral("touchFlickKey")), QStringLiteral("3"));
        }));
        const QVariantList segs = doc->flickSegments(QStringLiteral("e"));
        QCOMPARE(segs.size(), 1);
        QCOMPARE(segs[0].toMap().value(QStringLiteral("directions")).toString(), QStringLiteral("ne"));
        QCOMPARE(segs[0].toMap().value(QStringLiteral("keyId")).toString(), QStringLiteral("3"));
        const QString flick = doc->valueAt(QStringLiteral("/keys/e/flickId")).toString();
        QVERIFY(!flick.isEmpty());
        // A pointer into /flicks (a problem about the flick) opens the key that uses it.
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/0/0"));
        QVERIFY(panel()->keyId() != QStringLiteral("e"));
        win->navigate(QStringLiteral("/flicks/") + flick + QStringLiteral("/segments/0"));
        QCOMPARE(panel()->keyId(), QStringLiteral("e"));
        QVERIFY(oneStep([&] { click(QStringLiteral("touchFlickRemove0")); }));
        QVERIFY(doc->flickSegments(QStringLiteral("e")).isEmpty());
        QVERIFY(!doc->exists(QStringLiteral("/flicks/") + flick));
    }

    void placeButtons()
    {
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/1/1")); // s
        const QStringList second = row(0, 0, 1);
        QVERIFY(oneStep([&] { click(QStringLiteral("touchMoveLeft")); }));
        QCOMPARE(row(0, 0, 1).mid(0, 2), (QStringList{QStringLiteral("s"), QStringLiteral("a")}));
        QCOMPARE(page()->selectedIndex(), 0);
        QCOMPARE(panel()->keyId(), QStringLiteral("s"));
        QVERIFY(!find<QPushButton>(QStringLiteral("touchMoveLeft"))->isEnabled());
        QVERIFY(oneStep([&] { click(QStringLiteral("touchMoveRight")); }));
        QCOMPARE(row(0, 0, 1), second);
        QVERIFY(oneStep([&] { click(QStringLiteral("touchMoveToRowAbove")); }));
        QCOMPARE(row(0, 0, 0).value(1), QStringLiteral("s"));
        QCOMPARE(page()->selectedRow(), 0);
        QCOMPARE(page()->selectedIndex(), 1);
        QVERIFY(!find<QPushButton>(QStringLiteral("touchMoveToRowAbove"))->isEnabled());
        QVERIFY(oneStep([&] { click(QStringLiteral("touchMoveToRowBelow")); }));
        QCOMPARE(row(0, 0, 1), second);
        QCOMPARE(page()->selectedRow(), 1);

        // Add After: a character that names no key defines one that types it, in the same step.
        QVERIFY(!find<QPushButton>(QStringLiteral("touchAddKey"))->isEnabled());
        QVERIFY(oneStep([&] { type(find<QLineEdit>(QStringLiteral("touchNewKey")), QStringLiteral("ð")); }));
        QCOMPARE(row(0, 0, 1).value(2), QStringLiteral("ð"));
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/ð/output")).toString(), QStringLiteral("ð"));
        QCOMPARE(page()->selectedIndex(), 2);
        QCOMPARE(panel()->keyId(), QStringLiteral("ð"));
        QVERIFY(oneStep([&] { click(QStringLiteral("touchRemoveKey")); }));
        QCOMPARE(row(0, 0, 1), second);
        QCOMPARE(page()->selectedIndex(), 2);

        // A row of one key keeps it.
        win->navigate(QStringLiteral("/touch/0/layers/3/rows/1/1"));
        QCOMPARE(row(0, 3, 1).size(), 2);
        QVERIFY(oneStep([&] { click(QStringLiteral("touchRemoveKey")); }));
        QVERIFY(!find<QPushButton>(QStringLiteral("touchRemoveKey"))->isEnabled());
    }

    void rowHeight()
    {
        // Set 0 has no row heights: the first one writes one per row.
        win->navigate(QStringLiteral("/touch/0/layers/0/rows/1/0"));
        auto *height = find<QLineEdit>(QStringLiteral("touchRowHeight"));
        QCOMPARE(height->text(), QStringLiteral("1"));
        QVERIFY(oneStep([&] { type(height, QStringLiteral("1.5")); }));
        QCOMPARE(doc->countAt(QStringLiteral("/touch/0/layers/0/rowHeights")), doc->countAt(QStringLiteral("/touch/0/layers/0/rows")));
        QCOMPARE(doc->valueAt(QStringLiteral("/touch/0/layers/0/rowHeights/1")).toDouble(), 1.5);
        QCOMPARE(doc->valueAt(QStringLiteral("/touch/0/layers/0/rowHeights/0")).toDouble(), 1.0);
        // Set 1 has them.
        win->navigate(QStringLiteral("/touch/1/layers/0/rows/3/0"));
        QCOMPARE(height->text(), QString::number(doc->valueAt(QStringLiteral("/touch/1/layers/0/rowHeights/3")).toDouble()));
        QVERIFY(oneStep([&] { type(height, QStringLiteral("2")); }));
        QCOMPARE(doc->valueAt(QStringLiteral("/touch/1/layers/0/rowHeights/3")).toDouble(), 2.0);
        const int steps = doc->undoStack()->count();
        type(height, QString()); // a row always has a height
        QCOMPARE(doc->undoStack()->count(), steps);
        QCOMPARE(height->text(), QStringLiteral("2"));
    }
};

QTEST_MAIN(TestTouchKey)
#include "tst_touchkey.moc"
