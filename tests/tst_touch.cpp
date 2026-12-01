// The Touch Layout page in the real main window: keyboard-only navigation of the painted touch rows, places (not key
// ids) as the deck's selection, the row tools, dragging a key to another place, the set and layer controls and the
// empty state. Every edit is one undo step and undo gives back the file byte for byte. Asserts against the document,
// never against copied facts.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/mainwindow.h"
#include "ui/pages/touchpage.h"
#include "ui/ui.h"
#include "ui/views/touchdeckview.h"

#include <QAccessible>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QStyle>
#include <QStyleHints>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using namespace kbl;

class TestTouch : public QObject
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
    template<typename T> T *find(const char *name) const { return win->findChild<T *>(QLatin1String(name)); }
    QStringList row(int set, int layer, int r) const
    {
        const QString p = QStringLiteral("/touch/%1/layers/%2/rows/%3").arg(set).arg(layer).arg(r);
        QStringList out;
        for (int i = 0; i < doc->countAt(p); ++i)
            out << doc->valueAt(p + QStringLiteral("/%1").arg(i)).toString();
        return out;
    }
    QPoint centre(int r, int i) const { return deck()->keyRect(deck()->indexOf(TouchDeckView::placeName(r, i))).center(); }

    void drag(const QPoint &from, const QPoint &to)
    {
        QTest::mousePress(deck(), Qt::LeftButton, {}, from);
        QTest::mouseMove(deck(), from + QPoint(QApplication::startDragDistance() + 2, 0));
        QTest::mouseMove(deck(), to);
        QTest::mouseRelease(deck(), Qt::LeftButton, {}, to);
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
        QVERIFY(page() && deck());
    }

    void cleanup()
    {
        while (doc->canUndo())
            doc->undo();
        QCOMPARE(doc->bytes(), original);
    }

    void cleanupTestCase() { delete win; }

    void touchPageKeyboardOnly()
    {
        QTemporaryDir tmp;
        QVERIFY(doc->saveAs(tmp.filePath(QStringLiteral("same.kbl.json"))));
        QFile same(tmp.filePath(QStringLiteral("same.kbl.json")));
        QVERIFY(same.open(QIODevice::ReadOnly));
        QCOMPARE(same.readAll(), original);

        doc->navigate(QStringLiteral("/touch/0/layers/0/rows/1/0"));
        QTRY_VERIFY(deck()->hasFocus());
        QCOMPARE(page()->placeId(), QStringLiteral("a"));
        QTest::keyClick(deck(), Qt::Key_Right);
        QCOMPARE(page()->placeId(), QStringLiteral("s"));
        QTest::keyClick(deck(), Qt::Key_Up);
        QCOMPARE(page()->placeId(), QStringLiteral("w"));
        QTest::keyClick(deck(), Qt::Key_Down);
        QTest::keyClick(deck(), Qt::Key_Left);
        QCOMPARE(page()->placeId(), QStringLiteral("a"));
        QCOMPARE(page()->selectedRow(), 1);
        QCOMPARE(page()->selectedIndex(), 0);
        // Enter asks the key panel to take over.
        QSignalSpy edit(deck(), &KeyDeck::editRequested);
        QTest::keyClick(deck(), Qt::Key_Return);
        QCOMPARE(edit.count(), 1);
        // The row tools sit just before the keys in the tab order (where Tab reaches buttons at all: not by default
        // on macOS).
        auto *addBelow = find<QToolButton>("touchAddRowBelow");
        QVERIFY(addBelow->isEnabled());
        if (QGuiApplication::styleHints()->tabFocusBehavior() != Qt::TabFocusAllControls)
            QSKIP("Tab reaches only text fields and lists on this platform");
        for (int i = 0; i < 6 && !addBelow->hasFocus(); ++i)
            QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : win, Qt::Key_Backtab);
        QVERIFY2(addBelow->hasFocus(), "Tab does not reach Add Row Below");
        QTest::keyClick(addBelow, Qt::Key_Space);
        QCOMPARE(doc->countAt(QStringLiteral("/touch/0/layers/0/rows")), 4);
        QCOMPARE(row(0, 0, 2), QStringList{QStringLiteral("gap")});
        QCOMPARE(page()->selectedRow(), 2);
        QCOMPARE(doc->undoText(), QStringLiteral("Add row"));
    }

    void placesNotKeyIds()
    {
        // Set 1 names shift twice in its third row: each place is its own deck key.
        win->navigate(QStringLiteral("/touch/1/layers/0/rows/2/9"));
        QCOMPARE(page()->setIndex(), 1);
        QCOMPARE(page()->placeId(), QStringLiteral("shift"));
        QCOMPARE(page()->selectedIndex(), 9);
        QTest::keyClick(deck(), Qt::Key_Left);
        QCOMPARE(page()->selectedIndex(), 8);
        QCOMPARE(page()->placeId(), QStringLiteral("acute"));
        QAccessibleInterface *list = QAccessible::queryAccessibleInterface(deck());
        QVERIFY(list);
        QCOMPARE(list->role(), QAccessible::List);
        int keys = 0;
        for (int r = 0; r < deck()->rowCount(); ++r)
            keys += deck()->rowLength(r);
        QCOMPARE(list->childCount(), keys);
        QSet<QString> names;
        for (int i = 0; i < list->childCount(); ++i)
            names.insert(list->child(i)->text(QAccessible::Name));
        QCOMPARE(names.size(), keys);
        // A key pointer opens that key without a place.
        win->navigate(QStringLiteral("/keys/globe"));
        QCOMPARE(page()->selectedRow(), -1);
        QCOMPARE(page()->openedKey(), QStringLiteral("globe"));
        QVERIFY(find<QLabel>("touchKeyTitle")->text().contains(QStringLiteral("globe")));
    }

    void rowToolsUndo()
    {
        // Set 1 has row heights: they travel with the rows.
        const QString lp = QStringLiteral("/touch/1/layers/0");
        win->navigate(lp + QStringLiteral("/rows/3/1"));
        const int steps = doc->undoStack()->count();
        const QStringList bottom = row(1, 0, 3);
        const QVariant tall = doc->valueAt(lp + QStringLiteral("/rowHeights/3"));
        QCOMPARE(tall.toDouble(), 1.2);
        QVERIFY(!find<QToolButton>("touchMoveRowDown")->isEnabled());

        QTest::mouseClick(find<QToolButton>("touchMoveRowUp"), Qt::LeftButton);
        QCOMPARE(doc->undoStack()->count(), steps + 1);
        QCOMPARE(row(1, 0, 2), bottom);
        QCOMPARE(doc->valueAt(lp + QStringLiteral("/rowHeights/2")), tall);
        QCOMPARE(page()->selectedRow(), 2);
        QCOMPARE(page()->selectedIndex(), 1);

        QTest::mouseClick(find<QToolButton>("touchAddRowAbove"), Qt::LeftButton);
        QCOMPARE(doc->undoStack()->count(), steps + 2);
        QCOMPARE(doc->countAt(lp + QStringLiteral("/rows")), 5);
        QCOMPARE(doc->countAt(lp + QStringLiteral("/rowHeights")), 5);
        QCOMPARE(row(1, 0, 2), QStringList{QStringLiteral("gap")});
        QCOMPARE(page()->selectedRow(), 2);

        QTest::mouseClick(find<QToolButton>("touchRemoveRow"), Qt::LeftButton);
        QCOMPARE(doc->undoStack()->count(), steps + 3);
        QCOMPARE(doc->countAt(lp + QStringLiteral("/rows")), 4);
        QCOMPARE(row(1, 0, 2), bottom);

        QTest::mouseClick(find<QToolButton>("touchMoveRowDown"), Qt::LeftButton);
        QCOMPARE(doc->undoStack()->count(), steps + 4);
        QCOMPARE(row(1, 0, 3), bottom);
        QCOMPARE(doc->valueAt(lp + QStringLiteral("/rowHeights/3")), tall);
        QCOMPARE(page()->selectedRow(), 3);

        for (int i = 0; i < 4; ++i)
            doc->undo();
        QCOMPARE(doc->bytes(), original);
        // The selection stays a valid place through the undos.
        QVERIFY(page()->selectedRow() < deck()->rowCount());
    }

    void dragMovesKey()
    {
        win->navigate(QStringLiteral("/touch/0/layers/0"));
        const QStringList top = row(0, 0, 0);
        const int steps = doc->undoStack()->count();
        // A click selects and changes nothing.
        QTest::mouseClick(deck(), Qt::LeftButton, {}, centre(0, 0));
        QCOMPARE(page()->placeId(), top[0]);
        QCOMPARE(doc->undoStack()->count(), steps);

        // q dropped between e and r: one step, the selection follows the key.
        const QPoint between = (deck()->keyRect(deck()->indexOf(TouchDeckView::placeName(0, 2))).topRight()
                                + deck()->keyRect(deck()->indexOf(TouchDeckView::placeName(0, 3))).bottomLeft())
                               / 2;
        drag(centre(0, 0), between);
        QCOMPARE(doc->undoStack()->count(), steps + 1);
        QStringList want = top;
        want.move(0, 2);
        QCOMPARE(row(0, 0, 0), want);
        QCOMPARE(page()->selectedRow(), 0);
        QCOMPARE(page()->selectedIndex(), 2);
        QCOMPARE(page()->placeId(), top[0]);

        // To another row: in front of its first key.
        const QStringList second = row(0, 0, 1);
        const QRect a = deck()->keyRect(deck()->indexOf(TouchDeckView::placeName(1, 0)));
        drag(centre(0, 2), QPoint(a.left() + 2, a.center().y()));
        QCOMPARE(doc->undoStack()->count(), steps + 2);
        QCOMPARE(row(0, 0, 1).value(0), top[0]);
        QCOMPARE(row(0, 0, 1).mid(1), second);
        QCOMPARE(page()->selectedRow(), 1);
        QCOMPARE(page()->selectedIndex(), 0);

        // Dropped on its own place: nothing.
        drag(centre(1, 0), centre(1, 0) + QPoint(1, 1));
        QCOMPARE(doc->undoStack()->count(), steps + 2);

        doc->undo();
        doc->undo();
        QCOMPARE(doc->bytes(), original);
    }

    // Each set and layer tab is its text (in the font it is drawn with) and the same 12 px on either side.
    void tabsEvenPadding()
    {
        for (const char *name : {"touchSetRow", "touchLayerRow"}) {
            auto *bar = static_cast<ui::SelectorTabs *>(find<QTabBar>(name));
            QVERIFY(bar->count() > 0);
            for (int i = 0; i < bar->count(); ++i) {
                const int text = QFontMetrics(bar->labelFont(i)).horizontalAdvance(bar->tabText(i));
                QVERIFY2(qAbs(bar->tabRect(i).width() - text - 2 * ui::SelectorTabs::Padding) <= 1,
                         qPrintable(QStringLiteral("%1 tab %2 (%3): %4 px for %5 px of text").arg(QLatin1String(name)).arg(i)
                                        .arg(bar->tabText(i)).arg(bar->tabRect(i).width()).arg(text)));
            }
        }
    }

    void setsAndLayers()
    {
        auto *sets = find<QTabBar>("touchSetRow");
        auto *layers = find<QTabBar>("touchLayerRow");
        QCOMPARE(sets->count(), doc->touchSets().size());
        QCOMPARE(layers->count(), doc->touchLayers(0).size());
        sets->setCurrentIndex(1);
        QCOMPARE(page()->setIndex(), 1);
        QCOMPARE(layers->count(), doc->touchLayers(1).size());

        auto *orientation = find<QComboBox>("touchOrientation");
        const int steps = doc->undoStack()->count();
        orientation->setCurrentIndex(orientation->findData(QStringLiteral("landscape")));
        emit orientation->activated(orientation->currentIndex());
        QCOMPARE(doc->valueAt(QStringLiteral("/touch/1/orientation")).toString(), QStringLiteral("landscape"));
        orientation->setCurrentIndex(0);
        emit orientation->activated(0);
        QVERIFY(!doc->exists(QStringLiteral("/touch/1/orientation")));
        QCOMPARE(doc->undoStack()->count(), steps + 2);

        auto *minWidth = find<QLineEdit>("touchMinWidth");
        QCOMPARE(minWidth->text(), doc->valueAt(QStringLiteral("/touch/1/minDeviceWidth")).toString());
        minWidth->setFocus();
        minWidth->selectAll();
        QTest::keyClicks(minWidth, QStringLiteral("120"));
        QTest::keyClick(minWidth, Qt::Key_Return);
        QCOMPARE(doc->valueAt(QStringLiteral("/touch/1/minDeviceWidth")).toInt(), 120);
        QCOMPARE(doc->undoStack()->count(), steps + 3);

        // Add Layer: an id that is taken is refused in place; a new one is added and shown.
        layers->setCurrentIndex(0);
        find<QAction>("addTouchLayer")->trigger();
        auto *id = find<QLineEdit>("touchNewLayerId");
        QVERIFY(id->isVisible());
        QTest::keyClicks(id, doc->touchLayers(1).value(0).toMap().value(QStringLiteral("id")).toString());
        QTest::keyClick(id, Qt::Key_Return);
        QVERIFY(!find<QLabel>("touchNewLayerProblem")->text().isEmpty());
        QCOMPARE(doc->undoStack()->count(), steps + 3);
        id->clear();
        QTest::keyClicks(id, QStringLiteral("numbers"));
        QTest::keyClick(id, Qt::Key_Return);
        QVERIFY(!id->isVisible());
        QCOMPARE(doc->undoStack()->count(), steps + 4);
        const int last = int(doc->touchLayers(1).size()) - 1;
        QCOMPARE(doc->valueAt(QStringLiteral("/touch/1/layers/%1/id").arg(last)).toString(), QStringLiteral("numbers"));
        QCOMPARE(page()->layerIndex(), last);
        QCOMPARE(layers->currentIndex(), last);

        // Return layer of the shift layer (set 1, layer 1) back to stays, then the new layer removed.
        layers->setCurrentIndex(1);
        auto *back = find<QComboBox>("touchReturnLayer");
        QCOMPARE(back->currentData().toString(), doc->valueAt(QStringLiteral("/touch/1/layers/1/returnLayerId")).toString());
        back->setCurrentIndex(0);
        emit back->activated(0);
        QVERIFY(!doc->exists(QStringLiteral("/touch/1/layers/1/returnLayerId")));
        layers->setCurrentIndex(last);
        find<QAction>("removeTouchLayer")->trigger();
        QCOMPARE(doc->touchLayers(1).size(), last);
        QCOMPARE(page()->layerIndex(), 0);
        QCOMPARE(doc->undoStack()->count(), steps + 6);
    }

    void minWidthBelongsToItsSet()
    {
        auto *sets = find<QTabBar>("touchSetRow");
        auto *minWidth = find<QLineEdit>("touchMinWidth");
        sets->setCurrentIndex(1);
        const int steps = doc->undoStack()->count();
        // Typed but not committed, then another set: the text is dropped, never written to the other set.
        minWidth->setFocus();
        minWidth->selectAll();
        QTest::keyClicks(minWidth, QStringLiteral("55"));
        sets->setCurrentIndex(0);
        QCOMPARE(page()->setIndex(), 0);
        QVERIFY(minWidth->text().isEmpty()); // set 0 has none
        deck()->setFocus();
        QTRY_VERIFY(deck()->hasFocus());
        QVERIFY(!doc->exists(QStringLiteral("/touch/0/minDeviceWidth")));
        QCOMPARE(doc->undoStack()->count(), steps);
        // Emptied: the member goes.
        sets->setCurrentIndex(1);
        QVERIFY(!minWidth->text().isEmpty());
        minWidth->setFocus();
        minWidth->selectAll();
        QTest::keyClick(minWidth, Qt::Key_Delete);
        QTest::keyClick(minWidth, Qt::Key_Return);
        QVERIFY(!doc->exists(QStringLiteral("/touch/1/minDeviceWidth")));
        QCOMPARE(doc->undoStack()->count(), steps + 1);
    }

    void emptyStateAndFollowsTheDocument()
    {
        win->navigate(QStringLiteral("/touch/1/layers/2/rows/1/1"));
        QCOMPARE(page()->layerIndex(), 2);
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(win->showPage(QStringLiteral("touch")));
        QVERIFY(find<QWidget>("touchEmpty")->isVisible());
        QVERIFY(!deck()->isVisible());
        QCOMPARE(page()->setIndex(), 0);
        QCOMPARE(page()->selectedRow(), -1);
        QTest::mouseClick(find<QPushButton>("newTouchSet"), Qt::LeftButton);
        QCOMPARE(doc->touchSets().size(), 1);
        QCOMPARE(doc->undoStack()->count(), 1);
        QVERIFY(!find<QWidget>("touchEmpty")->isVisible());
        QVERIFY(deck()->isVisible());
        QVERIFY(deck()->rowCount() > 0);
        doc->undo();
        QVERIFY(find<QWidget>("touchEmpty")->isVisible());
        QVERIFY(win->openPath(data("touch-onscreen-targets.kbl.json")));
        QCOMPARE(page()->setIndex(), 0);
        QCOMPARE(page()->layerIndex(), 0);
    }

    void narrowPutsThePanelBelow()
    {
        // The window's other pages keep it wider than the page's own limit, so the page is tried on its own.
        TouchPage alone(doc, cli);
        alone.resize(500, 700);
        alone.show();
        QVERIFY(QTest::qWaitForWindowExposed(&alone));
        auto *box = alone.findChild<QWidget *>(QStringLiteral("touchKeyPanelBox"));
        auto *view = alone.findChild<QWidget *>(QStringLiteral("touchView"));
        const auto at = [&](QWidget *w) { return w->mapTo(&alone, QPoint(0, 0)); };
        QTRY_VERIFY(at(box).y() > at(view).y() + view->height() / 2);
        QCOMPARE(box->width(), alone.width() - 2 * alone.layout()->contentsMargins().left());
        alone.resize(1000, 700);
        QTRY_VERIFY(at(box).x() > at(view).x() + view->width() / 2);
        // At most 360, unless its fields need more (a wider style such as Windows', larger fonts): never narrower than
        // its content (TouchPage::fitPanel).
        QVERIFY2(box->width() <= qMax(360, box->minimumSizeHint().width()),
                 qPrintable(QStringLiteral("%1 > max(360, %2)").arg(box->width()).arg(box->minimumSizeHint().width())));
    }
};

QTEST_MAIN(TestTouch)
#include "tst_touch.moc"
