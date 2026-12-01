// The character picker: the bundled Unicode names and their search (names, code points, pasted characters, derived
// ranges, speed), and the picker window in the real main window (insert into the selected key's Text and Code points
// fields as one undo step each, recent picks, the button following its field, Esc, remembered geometry).
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ucdnames.h"
#include "ui/charpicker.h"
#include "ui/mainwindow.h"
#include "ui/pages/touchpage.h"
#include "ui/views/keydeckview.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QScreen>
#include <QTest>
#include <QToolButton>
#include <QTreeView>

using namespace kbl;

class TestCharPicker : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;

    static const UnicodeNames &names() { return UnicodeNames::bundled(); }
    static QList<char32_t> find(const char *query, int limit = 500)
    {
        return names().search(QString::fromUtf8(query), limit);
    }
    CharPicker *picker() const { return win->findChild<CharPicker *>(); }
    QLineEdit *field(const char *name) const { return win->findChild<QLineEdit *>(QLatin1String(name)); }
    QString text(const QString &position) const
    {
        return doc->bindingAt(0, position).value(QStringLiteral("value")).toString();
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
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
    }

    void cleanupTestCase() { delete win; }

    // --- the names ------------------------------------------------------------------------------------------------

    void bundledData()
    {
        QCOMPARE(names().version(), QStringLiteral("18.0.0")); // the UCD version yakbd-cli's normalisation uses
        QVERIFY2(names().namedCount() > 40000, qPrintable(QString::number(names().namedCount())));
        QCOMPARE(names().name(0x0060), QStringLiteral("GRAVE ACCENT"));
        QCOMPARE(names().name(0x4E00), QStringLiteral("CJK UNIFIED IDEOGRAPH-4E00"));
        QCOMPARE(names().name(0xF900), QStringLiteral("CJK COMPATIBILITY IDEOGRAPH-F900"));
        QCOMPARE(names().name(0xAC00), QStringLiteral("HANGUL SYLLABLE GA"));
        QCOMPARE(names().name(0xD7A3), QStringLiteral("HANGUL SYLLABLE HIH"));
        // Controls, surrogates, private use and unassigned code points have no name here.
        for (char32_t cp : {char32_t(0x0009), char32_t(0x0085), char32_t(0xD800), char32_t(0xE000), char32_t(0x10FFFD),
                            char32_t(0x0378)})
            QVERIFY2(names().name(cp).isEmpty(), qPrintable(UnicodeNames::codePointText(cp)));
    }

    void searchByNameWords()
    {
        QCOMPARE(find("tilde").value(0), char32_t(0x007E)); // the exact name first
        const QList<char32_t> tilde = find("tilde");
        QVERIFY(tilde.contains(0x0303) && tilde.contains(0x00F1)); // COMBINING TILDE, ... N WITH TILDE
        const QList<char32_t> acute = find("acute");
        QVERIFY(acute.indexOf(0x00B4) < 3); // ACUTE ACCENT among the shortest names with the whole word (ACUTE ANGLE)
        QVERIFY(acute.contains(0x0301) && acute.contains(0x00E9));
        QCOMPARE(find("vulgar fraction one sixth").value(0), char32_t(0x2159));
        QCOMPARE(find("Vulgar  Fraction ONE sixth").value(0), char32_t(0x2159)); // case and spaces do not matter
        QCOMPARE(find("latin small letter e with acute").value(0), char32_t(0x00E9));
        // Words start at word starts only: "one" does not find NONE ("SIXTH" alone finds fractions).
        for (char32_t cp : find("one"))
            QVERIFY2(names().name(cp).contains(QRegularExpression(QStringLiteral("(^|[ -])ONE"))), qPrintable(names().name(cp)));
        QVERIFY(find("xyzzy nothing").isEmpty());
        // Hangul syllables by name; derived ranges by their prefix and a member's hex.
        QCOMPARE(find("hangul syllable ga").value(0), char32_t(0xAC00));
        QVERIFY(find("cjk unified ideograph 4e00").contains(0x4E00));
        QCOMPARE(find("egyptian hieroglyph", 10).size(), 10);
    }

    void searchByCodePoint()
    {
        for (const char *q : {"U+0060", "u+60", "0x60", "0X0060", " U+0060 "})
            QCOMPARE(find(q), QList<char32_t>{0x0060});
        QCOMPARE(find("60").value(0), char32_t(0x0060)); // bare hex with a digit: the code point first
        QCOMPARE(find("e9").value(0), char32_t(0x00E9));
        const QList<char32_t> face = find("face"); // bare hex without a digit: a name word first, the code point last
        QVERIFY(face.size() > 2);
        QVERIFY(face.value(0) != char32_t(0xFACE));
        QCOMPARE(face.last(), char32_t(0xFACE));
        // Typed code points reach controls and unassigned ones too, never surrogates or beyond U+10FFFF.
        QCOMPARE(find("U+0009"), QList<char32_t>{0x0009});
        QCOMPARE(find("U+0378"), QList<char32_t>{0x0378});
        QVERIFY(find("U+D800").isEmpty());
        QVERIFY(find("U+110000").isEmpty());
        // ...but no name search finds a control.
        QVERIFY(!find("tab").contains(0x0009));
    }

    void searchByPastedCharacter()
    {
        QCOMPARE(find("é"), QList<char32_t>{0x00E9});
        QCOMPARE(find("`"), QList<char32_t>{0x0060});
        QCOMPARE(find("é"), (QList<char32_t>{0x0065, 0x0301})); // decomposed: both code points
        QCOMPARE(find("😀"), QList<char32_t>{0x1F600});
        QCOMPARE(find("a").value(0), char32_t(0x0061)); // a single letter: itself first, then names
    }

    void combiningMarksOnADottedCircle()
    {
        QVERIFY(names().isMark(0x0301));
        QVERIFY(names().isMark(0x0903)); // Mc
        QVERIFY(!names().isMark(0x00B4));
        QCOMPARE(names().glyph(0x0301), QStringLiteral("◌́"));
        QCOMPARE(names().glyph(0x00B4), QStringLiteral("´"));
    }

    void searchIsFast()
    {
        {
            QFile f(QStringLiteral(":/yakbd/unicode/names.txt"));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QElapsedTimer t;
            t.start();
            const UnicodeNames loaded(f.readAll());
            qInfo("loading the names: %d named, %d ranges in %lld ms", loaded.namedCount(), loaded.rangeCount(), t.elapsed());
        }
        QVERIFY(names().namedCount() > 0); // loaded once, before the searches are timed
        // The worst cases: one letter (every name with a word starting with it) and a whole derived range.
        for (const char *q : {"e", "s", "letter", "cjk", "latin small letter"}) {
            QElapsedTimer t;
            t.start();
            int total = 0;
            names().search(QString::fromLatin1(q), 500, &total);
            const qint64 ms = t.elapsed();
            qInfo("search \"%s\": %d found in %lld ms", q, total, ms);
            QVERIFY2(ms < 50, qPrintable(QStringLiteral("%1 ms").arg(ms)));
        }
    }

    // --- the window -----------------------------------------------------------------------------------------------

    void insertIntoTheSelectedKey()
    {
        QVERIFY(win->openPath(QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QStringLiteral("latin-altgr-deadkeys.kbl.json"))));
        QVERIFY(win->showPage(QStringLiteral("keyboard")));
        auto *deck = win->findChild<KeyDeckView *>(QStringLiteral("keyboardView"));
        deck->setSelected(QStringLiteral("KeyQ"));
        QLineEdit *cp = field("bindingCodePoints"), *txt = field("bindingText");
        QTRY_VERIFY(cp->isVisible());
        const QString before = text(QStringLiteral("KeyQ"));
        QVERIFY(!before.isEmpty());

        // The button beside Code points opens the picker for that field.
        auto *button = win->findChild<QToolButton *>(QStringLiteral("bindingCodePointsPicker"));
        QVERIFY(button && button->isVisible());
        QVERIFY(!button->visibleRegion().isEmpty()); // not clipped by the narrow panel
        QVERIFY(!button->accessibleName().isEmpty());
        button->click();
        QVERIFY(picker()->isVisible());
        QVERIFY(picker()->isWindow());
        QVERIFY(!picker()->isModal());
        QCOMPARE(picker()->target(), cp);

        // Code points: " U+XXXX" appended; one undo step.
        picker()->setQuery(QStringLiteral("combining acute accent"));
        QCOMPARE(picker()->shown().value(0), char32_t(0x0301));
        auto *insertButton = picker()->findChild<QPushButton *>(QStringLiteral("pickerInsert"));
        QVERIFY(insertButton->isEnabled());
        insertButton->click();
        QCOMPARE(text(QStringLiteral("KeyQ")), before + QStringLiteral("́"));
        QCOMPARE(cp->text(), codePoints(before + QStringLiteral("́")));
        QVERIFY(doc->canUndo());
        doc->undo();
        QCOMPARE(text(QStringLiteral("KeyQ")), before);
        QVERIFY(!doc->canUndo());

        // Another key selected while the picker stays open: picks go to that key. Text: the character appended.
        deck->setSelected(QStringLiteral("KeyW"));
        const QString w = text(QStringLiteral("KeyW"));
        txt->setFocus(); // the last focused pick field is the target
        QTRY_COMPARE(picker()->target(), txt);
        QVERIFY(picker()->insert(0x007E));
        QCOMPARE(text(QStringLiteral("KeyW")), w + QStringLiteral("~"));
        QCOMPARE(text(QStringLiteral("KeyQ")), before);
        doc->undo();
        QCOMPARE(text(QStringLiteral("KeyW")), w);
        QVERIFY(!doc->canUndo());

        // Enter in the search inserts the current row.
        picker()->setQuery(QStringLiteral("U+00E6"));
        QTest::keyClick(picker()->findChild<QLineEdit *>(QStringLiteral("pickerSearch")), Qt::Key_Return);
        QCOMPARE(text(QStringLiteral("KeyW")), w + QStringLiteral("æ"));
        doc->undo();

        // A hidden field takes nothing (a dead-key binding hides Text and Code points); the button hides with it.
        cp->setFocus();
        QTRY_COMPARE(picker()->target(), cp);
        cp->hide();
        QVERIFY(!button->isVisible());
        QVERIFY(!picker()->insert(0x0041));
        QVERIFY(!doc->canUndo());
        QVERIFY(!picker()->findChild<QLabel *>(QStringLiteral("pickerInto"))->text().isEmpty());
        cp->show();
        QVERIFY(button->isVisible());
    }

    void recentPicksFirst()
    {
        QVERIFY(win->showPage(QStringLiteral("keyboard")));
        win->findChild<KeyDeckView *>(QStringLiteral("keyboardView"))->setSelected(QStringLiteral("KeyE"));
        QLineEdit *txt = field("bindingText");
        QTRY_VERIFY(txt->isVisible());
        picker()->openFor(txt);
        QVERIFY(picker()->insert(0x007E));
        QVERIFY(picker()->insert(0x0060));
        QVERIFY(picker()->insert(0x00B4));
        QVERIFY(picker()->insert(0x0060));
        while (doc->canUndo())
            doc->undo();
        QCOMPARE(settings->pickerRecent().mid(0, 3),
                 (QStringList{QStringLiteral("U+0060"), QStringLiteral("U+00B4"), QStringLiteral("U+007E")}));
        picker()->setQuery(QString());
        QCOMPARE(picker()->shown().mid(0, 3), (QList<char32_t>{0x0060, 0x00B4, 0x007E}));
        // Among search results the recent ones come first.
        picker()->setQuery(QStringLiteral("tilde"));
        QCOMPARE(picker()->shown().value(0), char32_t(0x007E));
        picker()->setQuery(QStringLiteral("accent"));
        QCOMPARE(picker()->shown().mid(0, 2), (QList<char32_t>{0x0060, 0x00B4}));
    }

    void escClosesAndGeometryIsKept()
    {
        picker()->openFor(nullptr);
        QVERIFY(picker()->isVisible());
        // A place well inside the screen (a place partly off it comes back moved inside, frame included).
        const QRect avail = picker()->screen()->availableGeometry();
        picker()->setGeometry(QRect(avail.center() - QPoint(150, 140), QSize(320, 300)));
        const QRect moved = picker()->geometry(); // as the window manager and the minimum size made it
        QTest::keyClick(picker()->findChild<QLineEdit *>(QStringLiteral("pickerSearch")), Qt::Key_Escape);
        QVERIFY(!picker()->isVisible());
        QCOMPARE(settings->pickerGeometry(), moved);
        picker()->openFor(nullptr);
        QCOMPARE(picker()->geometry(), moved);
        picker()->close();
    }

    // Fields and buttons fit the width of the key panel, the touch key panel and the Dead Keys page: nothing is cut
    // off at the right, also in the smallest window with fonts half as large again (WinUI3Style at 150 % draws
    // larger than Fusion at 100 %).
    void nothingClippedAtTheRight_data()
    {
        QTest::addColumn<qreal>("fontScale");
        QTest::newRow("100%") << 1.0;
        QTest::newRow("150% fonts") << 1.5;
    }

    void nothingClippedAtTheRight()
    {
        QFETCH(qreal, fontScale);
        const QFont before = QApplication::font();
        QFont f = before;
        f.setPointSizeF(f.pointSizeF() * fontScale);
        QApplication::setFont(f);
        const QSize size = win->size();
        const auto restore = qScopeGuard([&] {
            QApplication::setFont(before);
            win->resize(size);
        });
        win->resize(win->minimumSize());
        const auto check = [](const char *where, QWidget *in) {
            QApplication::processEvents();
            QStringList cut;
            QVERIFY2(in, where);
            for (QWidget *w : in->findChildren<QWidget *>()) {
                if (!w->isVisible() || !(qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractButton *>(w)
                                          || qobject_cast<QComboBox *>(w) || qobject_cast<QLabel *>(w)))
                    continue;
                if (qobject_cast<QAbstractItemView *>(w->parentWidget() ? w->parentWidget()->parentWidget() : nullptr))
                    continue; // item editors and the like
                const QRect seen = w->visibleRegion().boundingRect();
                if (!seen.isEmpty() && seen.width() < w->width())
                    cut << QStringLiteral("%1 %2 (%3 of %4)").arg(QString::fromLatin1(w->metaObject()->className()),
                                                                  w->objectName()).arg(seen.width()).arg(w->width());
            }
            QVERIFY2(cut.isEmpty(), qPrintable(QLatin1String(where) + QLatin1String(": ") + cut.join(QLatin1String(", "))));
        };
        QVERIFY(win->openPath(QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QStringLiteral("latin-altgr-deadkeys.kbl.json"))));
        QVERIFY(win->showPage(QStringLiteral("keyboard")));
        win->findChild<KeyDeckView *>(QStringLiteral("keyboardView"))->setSelected(QStringLiteral("KeyQ"));
        check("key panel", win->findChild<QWidget *>(QStringLiteral("keyPanel")));
        QVERIFY(win->showPage(QStringLiteral("deadkeys")));
        check("dead keys", win->pageIfCreated(QStringLiteral("deadkeys")));
        QVERIFY(win->openPath(QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QStringLiteral("touch-onscreen-targets.kbl.json"))));
        QVERIFY(win->showPage(QStringLiteral("touch")));
        qobject_cast<TouchPage *>(win->pageIfCreated(QStringLiteral("touch")))->selectPlace(0, 0);
        check("touch key panel", win->findChild<QWidget *>(QStringLiteral("touchKeyPanel")));
    }

    void accessibleNames()
    {
        for (const char *name : {"pickerSearch", "pickerList"}) {
            auto *w = picker()->findChild<QWidget *>(QLatin1String(name));
            QVERIFY2(w && !w->accessibleName().isEmpty(), name);
        }
        picker()->setQuery(QStringLiteral("U+0301"));
        auto *list = picker()->findChild<QTreeView *>(QStringLiteral("pickerList"));
        QCOMPARE(list->model()->index(0, 0).data(Qt::AccessibleTextRole).toString(),
                 QStringLiteral("U+0301 COMBINING ACUTE ACCENT"));
        // The touch key panel and the Dead Keys page use the same picker button.
        QVERIFY(win->showPage(QStringLiteral("deadkeys")));
        QVERIFY(win->findChild<QToolButton *>(QStringLiteral("newEntryResultPicker")));
        QVERIFY(win->findChild<QToolButton *>(QStringLiteral("deadKeySpacingPicker")));
    }
};

QTEST_MAIN(TestCharPicker)
#include "tst_charpicker.moc"
