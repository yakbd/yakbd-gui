// The Keyboard page in the real main window: layer tabs and their menu, the painted keyboard (arrow keys, Enter,
// its accessible list of keys), the key panel's text and code-point fields, and navigation from a JSON pointer.
// Asserts against the document, never against copied facts.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/mainwindow.h"
#include "ui/pages/keyboardpage.h"
#include "ui/pages/keypanel.h"
#include "ui/ui.h"
#include "ui/views/keydeckview.h"

#include <QAccessible>
#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QTabBar>
#include <QTest>
#include <QToolButton>

using namespace kbl;

class TestKeyboard : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;

    static QString data(const char *name)
    {
        return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
    }
    KeyboardPage *page() const { return qobject_cast<KeyboardPage *>(win->pageIfCreated(QStringLiteral("keyboard"))); }
    KeyDeckView *deck() const { return win->findChild<KeyDeckView *>(QStringLiteral("keyboardView")); }
    QTabBar *tabs() const { return win->findChild<QTabBar *>(QStringLiteral("layerRow")); }
    QLineEdit *field(const char *name) const { return win->findChild<QLineEdit *>(QLatin1String(name)); }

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
        // The first page exists before any document is open.
        QVERIFY(page());
    }

    void init()
    {
        QVERIFY(win->openPath(data("latin-altgr-deadkeys.kbl.json")));
        QVERIFY(win->showPage(QStringLiteral("keyboard")));
    }

    void cleanup()
    {
        while (doc->canUndo())
            doc->undo();
    }

    void cleanupTestCase() { delete win; }

    void keyboardShowsLayers()
    {
        QVERIFY(deck());
        QCOMPARE(deck()->rowCount(), doc->keyboardRows(0).size());
        QVERIFY(deck()->rowCount() >= 5);
        const int layers = doc->layers().size();
        QVERIFY(layers >= 5);
        QCOMPARE(tabs()->count(), layers);
        QCOMPARE(tabs()->tabText(1), doc->layers().value(1).toMap().value(QStringLiteral("label")).toString());
        page()->setLayerIndex(4);
        QCOMPARE(deck()->layer(), 4);
        QCOMPARE(tabs()->currentIndex(), 4);
        // A click on a tab switches the keyboard to that layer.
        QTest::mouseClick(tabs(), Qt::LeftButton, {}, tabs()->tabRect(0).center());
        QCOMPARE(page()->layerIndex(), 0);
        QCOMPARE(deck()->layer(), 0);
        // The keys show the layer's bindings.
        page()->setLayerIndex(1);
        const int q = deck()->indexOf(QStringLiteral("KeyQ"));
        QVERIFY(q >= 0);
        QCOMPARE(deck()->keys()[size_t(q)].label, doc->bindingAt(1, QStringLiteral("KeyQ")).value(QStringLiteral("display")).toString());
    }

    void arrowKeysEnterAndEdit()
    {
        KeyDeckView *view = deck();
        view->setFocus();
        QTRY_VERIFY(view->hasFocus());
        view->setSelected(QStringLiteral("KeyQ"));
        QTest::keyClick(view, Qt::Key_Right);
        QCOMPARE(view->selected(), QStringLiteral("KeyW"));
        QTest::keyClick(view, Qt::Key_Down);
        QVERIFY2(view->selected() == QLatin1String("KeyS") || view->selected() == QLatin1String("KeyA"),
                 qPrintable(view->selected()));
        view->setSelected(QStringLiteral("KeyS"));
        QTest::keyClick(view, Qt::Key_Return);
        QLineEdit *text = field("bindingText");
        QVERIFY(text);
        QTRY_VERIFY(text->hasFocus());
        QCOMPARE(text->text(), doc->bindingAt(0, QStringLiteral("KeyS")).value(QStringLiteral("value")).toString());
        QCOMPARE(text->text(), QStringLiteral("s"));
        text->selectAll();
        QTest::keyClick(text, Qt::Key_X);
        QTest::keyClick(text, Qt::Key_Tab); // focus leaves: the edit is committed
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyS")).value(QStringLiteral("value")).toString(), QStringLiteral("x"));
        QVERIFY(doc->dirty());
        QCOMPARE(deck()->keys()[size_t(deck()->indexOf(QStringLiteral("KeyS")))].label, QStringLiteral("x"));
        doc->undo();
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyS")).value(QStringLiteral("value")).toString(), QStringLiteral("s"));
        QVERIFY(!doc->dirty());
        QCOMPARE(text->text(), QStringLiteral("s"));
    }

    void codePointsField()
    {
        page()->setSelected(QStringLiteral("KeyE"));
        QLineEdit *cp = field("bindingCodePoints");
        QVERIFY(cp);
        QCOMPARE(cp->text(), QStringLiteral("U+0065"));
        cp->setFocus();
        QTRY_VERIFY(cp->hasFocus());
        cp->selectAll();
        QTest::keyClicks(cp, QStringLiteral("U+0065 U+0301"));
        QTest::keyClick(cp, Qt::Key_Return);
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyE")).value(QStringLiteral("value")).toString(), QStringLiteral("e\u0301"));
        QCOMPARE(field("bindingText")->text(), QStringLiteral("e\u0301"));
        const int steps = doc->undoStack()->count();
        // Not code points: marked, and the document stays as it is.
        cp->selectAll();
        QTest::keyClicks(cp, QStringLiteral("U+ZZ"));
        QTest::keyClick(cp, Qt::Key_Return);
        QVERIFY(cp->property("invalid").toBool());
        QCOMPARE(doc->undoStack()->count(), steps);
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyE")).value(QStringLiteral("value")).toString(), QStringLiteral("e\u0301"));
        QString t;
        QVERIFY(KeyPanel::fromCodePoints(QStringLiteral("0x41, U+1F600"), &t));
        QCOMPARE(t, QStringLiteral("A") + QString::fromUcs4(U"\U0001F600", 1));
        QVERIFY(!KeyPanel::fromCodePoints(QStringLiteral("U+D800"), &t));
    }

    void navigateFromPointer()
    {
        QVERIFY(win->showPage(QStringLiteral("metadata")));
        win->navigate(QStringLiteral("/hardware/layers/5/bindings/KeyZ"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("keyboard"));
        QCOMPARE(page()->layerIndex(), 5);
        QCOMPARE(page()->selected(), QStringLiteral("KeyZ"));
        QCOMPARE(tabs()->currentIndex(), 5);
        QTRY_VERIFY(deck()->hasFocus());
        win->navigate(QStringLiteral("/positions/KeyA"));
        QCOMPARE(page()->selected(), QStringLiteral("KeyA"));
        QCOMPARE(page()->layerIndex(), 5);
        auto *panel = win->findChild<KeyPanel *>(QStringLiteral("keyPanel"));
        QCOMPARE(panel->layer(), 5);
        QCOMPARE(panel->position(), QStringLiteral("KeyA"));
    }

    // The layer tabs are compact (WinUI SelectorBar: the text and 12 px on either side, no minimum width) and stand
    // without a "Layer" label before them.
    void layerTabsCompact()
    {
        QTabBar *bar = tabs();
        QVERIFY(bar->count() > 1);
        QFont bold = bar->font();
        bold.setWeight(QFont::DemiBold);
        for (int i = 0; i < bar->count(); ++i) {
            const int most = QFontMetrics(bold).horizontalAdvance(bar->tabText(i)) + 2 * ui::SelectorTabs::Padding;
            QVERIFY2(bar->tabRect(i).width() <= most,
                     qPrintable(QStringLiteral("tab %1 is %2 px, at most %3").arg(i).arg(bar->tabRect(i).width()).arg(most)));
        }
        for (QLabel *l : page()->findChildren<QLabel *>())
            QVERIFY2(l->text() != QStringLiteral("Layer"), "a Layer label before the tabs");
    }

    // The selected layer's tab is always shown whole; a narrow window scrolls the tabs, and the menu lists every
    // layer.
    void layerRowShowsWholeTabs()
    {
        QTabBar *bar = tabs();
        const int layers = doc->layers().size();
        const auto visibleSpan = [bar] {
            int left = 0, right = bar->width();
            for (QToolButton *b : bar->findChildren<QToolButton *>()) {
                if (!b->isVisible())
                    continue;
                if (b->geometry().center().x() < bar->width() / 2)
                    left = qMax(left, b->geometry().right() + 1);
                else
                    right = qMin(right, b->geometry().left());
            }
            return qMakePair(left, right);
        };
        const auto scrolls = [bar] {
            for (QToolButton *b : bar->findChildren<QToolButton *>())
                if (b->isVisible())
                    return true;
            return false;
        };
        const int oldWidth = win->width();
        for (int width : {760, 992, 1360}) {
            win->resize(width, win->height());
            QTRY_COMPARE(win->width(), width);
            QTest::qWait(50);
            if (width == 760) // this file's layers do not fit there: the case under test
                QVERIFY2(scrolls(), "the layer tabs fit at 760 px");
            for (int i = 0; i < layers; ++i) {
                page()->setLayerIndex(i);
                QCOMPARE(bar->currentIndex(), i);
                QTRY_VERIFY2_WITH_TIMEOUT(
                    [&] {
                        const auto span = visibleSpan();
                        const QRect r = bar->tabRect(i);
                        // A tab wider than the visible part (offscreen on Windows: no fonts, wide fallback
                        // glyphs) cannot be whole; then it must at least be in view.
                        if (r.width() > span.second - span.first)
                            return r.right() >= span.first && r.left() < span.second;
                        return r.left() >= span.first && r.right() < span.second;
                    }(),
                    qPrintable(QStringLiteral("width %1, layer %2: tab %3..%4 outside %5..%6").arg(width).arg(i)
                                   .arg(bar->tabRect(i).left()).arg(bar->tabRect(i).right())
                                   .arg(visibleSpan().first).arg(visibleSpan().second)),
                    3000);
            }
        }
        win->resize(oldWidth, win->height());
        // The menu lists all layers and picks one.
        auto *menu = win->findChild<QMenu *>(QStringLiteral("layerMenu"));
        QVERIFY(menu);
        QMetaObject::invokeMethod(menu, "aboutToShow");
        QCOMPARE(menu->actions().size(), layers);
        QVERIFY(menu->actions().value(page()->layerIndex())->isChecked());
        menu->actions().value(2)->trigger();
        QCOMPARE(page()->layerIndex(), 2);
        QCOMPARE(bar->currentIndex(), 2);
    }

    // Assistive technology sees the keyboard as a list with one item per key, named by position and label.
    void deckAccessibleChildren()
    {
        KeyDeckView *view = deck();
        QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(view);
        QVERIFY(iface);
        QCOMPARE(iface->role(), QAccessible::List);
        QCOMPARE(iface->text(QAccessible::Name), QStringLiteral("Keyboard"));
        QCOMPARE(iface->childCount(), int(view->keys().size()));
        const int q = view->indexOf(QStringLiteral("KeyQ"));
        QAccessibleInterface *child = iface->child(q);
        QVERIFY(child && child->isValid());
        QCOMPARE(child->role(), QAccessible::ListItem);
        const QString label = doc->bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("display")).toString();
        QCOMPARE(child->text(QAccessible::Name), QStringLiteral("KeyQ, ") + label);
        QCOMPARE(iface->indexOfChild(child), q);
        QCOMPARE(child->parent(), iface);
        QVERIFY(!child->rect().isEmpty());
        QCOMPARE(iface->childAt(child->rect().center().x(), child->rect().center().y()), child);
        view->setSelected(QStringLiteral("KeyW"));
        QVERIFY(!child->state().selected);
        view->setSelected(QStringLiteral("KeyQ"));
        QVERIFY(child->state().selected);
        view->setFocus();
        QTRY_VERIFY(view->hasFocus());
        QCOMPARE(iface->focusChild(), child);
    }

    // The page lives across documents: it reads each one and forgets the previous selection.
    void followsTheDocument()
    {
        page()->setLayerIndex(3);
        page()->setSelected(QStringLiteral("KeyQ"));
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QCOMPARE(page()->layerIndex(), 0);
        QCOMPARE(page()->selected(), QString());
        QCOMPARE(tabs()->count(), doc->layers().size());
        QCOMPARE(deck()->rowCount(), doc->keyboardRows(0).size());
        // A position edit is one undo step.
        page()->setSelected(QStringLiteral("KeyQ"));
        QLineEdit *scan = field("scanCode");
        const QString before = doc->positionInfo(QStringLiteral("KeyQ")).value(QStringLiteral("scanCode")).toString();
        scan->setFocus();
        QTRY_VERIFY(scan->hasFocus());
        scan->selectAll();
        QTest::keyClicks(scan, QStringLiteral("2C"));
        QTest::keyClick(scan, Qt::Key_Return);
        QCOMPARE(doc->positionInfo(QStringLiteral("KeyQ")).value(QStringLiteral("scanCode")).toString(), QStringLiteral("2C"));
        QCOMPARE(doc->undoStack()->count(), 1);
        doc->undo();
        QCOMPARE(doc->positionInfo(QStringLiteral("KeyQ")).value(QStringLiteral("scanCode")).toString(), before);
        QCOMPARE(scan->text(), before);
    }

    // In a small window the keyboard is never cut off: the column scrolls, and a key selected by the arrow keys is
    // scrolled into view.
    void smallWindowScrolls()
    {
        const QSize before = win->size();
        // Wide and low: the keys grow with the width, the height is the smallest the window allows.
        const QSize small(1360, win->minimumSize().expandedTo(win->minimumSizeHint()).height());
        win->resize(small);
        QTRY_COMPARE(win->size(), small);
        auto *scroll = win->findChild<QScrollArea *>(QStringLiteral("keyboardScroll"));
        QVERIFY(scroll);
        QCOMPARE(scroll->focusPolicy(), Qt::NoFocus);
        KeyDeckView *view = deck();
        QTRY_VERIFY(view->height() >= view->heightForWidth(view->width()));
        QVERIFY2(view->geometry().bottom() < scroll->widget()->height(), "the column holds the whole keyboard");
        if (scroll->verticalScrollBar()->maximum() == 0) {
            win->resize(before);
            QSKIP("the keyboard fits this style's smallest window: nothing to scroll to");
        }
        view->setFocus();
        QTRY_VERIFY(view->hasFocus());
        view->setSelected(QStringLiteral("KeyQ"));
        for (int i = 0; i < 6; ++i)
            QTest::keyClick(view, Qt::Key_Down);
        const int index = view->indexOf(view->selected());
        QVERIFY(index >= 0);
        const QRect key = view->keyRect(index);
        const QRect shown(view->mapFrom(scroll->viewport(), QPoint(0, 0)), scroll->viewport()->size());
        QVERIFY2(shown.contains(key), qPrintable(QStringLiteral("%1 not in view").arg(view->selected())));
        win->resize(before);
    }
};

QTEST_MAIN(TestKeyboard)
#include "tst_keyboard.moc"
