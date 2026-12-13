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
#include <QCheckBox>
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

    // The layer tabs are compact (WinUI SelectorBar: the text in the font it is drawn with and 12 px on either side,
    // no minimum width), the same for short and long labels and for the selected tab, and stand without a "Layer"
    // label before them.
    void layerTabsCompact()
    {
        auto *bar = static_cast<ui::SelectorTabs *>(tabs());
        QVERIFY(bar->count() > 1);
        QVERIFY(bar->testAttribute(Qt::WA_SetFont)); // a style's own label font (WinUI3Style's 12 px) never applies
        for (int selected : {0, bar->count() - 1}) {
            page()->setLayerIndex(selected);
            QTRY_COMPARE(bar->currentIndex(), selected);
            for (int i = 0; i < bar->count(); ++i) {
                const int text = QFontMetrics(bar->labelFont(i)).horizontalAdvance(bar->tabText(i));
                const int padding = bar->tabRect(i).width() - text;
                QVERIFY2(qAbs(padding - 2 * ui::SelectorTabs::Padding) <= 1,
                         qPrintable(QStringLiteral("selected %1: tab %2 (%3) is %4 px for %5 px of text")
                                        .arg(selected).arg(i).arg(bar->tabText(i)).arg(bar->tabRect(i).width()).arg(text)));
            }
        }
        page()->setLayerIndex(0);
        for (QLabel *l : page()->findChildren<QLabel *>())
            QVERIFY2(l->text() != QStringLiteral("Layer"), "a Layer label before the tabs");
    }

    // With the last layer selected the last tab ends at the scroll buttons, also after the window grew from a width
    // where that tab did not fit (styles with a tear indicator, such as WinUI3Style, left a gap there).
    void lastTabMeetsTheScrollButtons()
    {
        QTabBar *bar = tabs();
        const int oldWidth = win->width();
        const int last = bar->count() - 1;
        page()->setLayerIndex(last);
        QCOMPARE(bar->currentIndex(), last);
        for (int width = 760; width <= 1360; width += 16) {
            win->resize(700, win->height()); // as narrow as the window gets (its minimum width), then wider in one step
            QTest::qWait(20);
            win->resize(width, win->height());
            QTRY_COMPARE(win->width(), width);
            QToolButton *left = nullptr;
            for (QToolButton *b : bar->findChildren<QToolButton *>())
                if (b->isVisible() && (!left || b->geometry().left() < left->geometry().left()))
                    left = b;
            if (!left)
                continue; // every tab fits: no buttons
            // No gap before the buttons (a tab wider than the space left for it runs under them).
            QTRY_VERIFY2_WITH_TIMEOUT(bar->tabRect(last).right() + 1 >= left->geometry().left(),
                                      qPrintable(QStringLiteral("width %1: last tab ends at %2, the buttons start at %3")
                                                     .arg(width).arg(bar->tabRect(last).right() + 1).arg(left->geometry().left())),
                                      1000);
        }
        win->resize(oldWidth, win->height());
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

    // Show All Keys (remembered in the settings) shows the keys the layout does not use yet, such as F13 above F1;
    // one bound there becomes part of the layout and stays when the toggle is off again.
    void showAllKeysMakesUnusedKeysBindable()
    {
        auto *toggle = win->findChild<QCheckBox *>(QStringLiteral("showAllKeys"));
        QVERIFY(toggle);
        QVERIFY(toggle->isVisible());
        QVERIFY(!toggle->isChecked());
        KeyDeckView *view = deck();
        QCOMPARE(view->indexOf(QStringLiteral("F13")), -1);
        toggle->click();
        QVERIFY(settings->showAllKeys());
        const int f13 = view->indexOf(QStringLiteral("F13")), f1 = view->indexOf(QStringLiteral("F1"));
        QVERIFY(f13 >= 0 && f1 >= 0);
        QVERIFY(view->indexOf(QStringLiteral("Numpad0")) >= 0);
        QCOMPARE(view->keyRect(f13).left(), view->keyRect(f1).left());
        QVERIFY(view->keyRect(f13).bottom() < view->keyRect(f1).top());
        QVERIFY(view->keys()[size_t(f13)].absent);
        // A click on it selects it; the key panel binds it.
        QTest::mouseClick(view, Qt::LeftButton, {}, view->keyRect(f13).center());
        QCOMPARE(view->selected(), QStringLiteral("F13"));
        QTest::keyClick(view, Qt::Key_Return);
        QLineEdit *text = field("bindingText");
        QTRY_VERIFY(text->hasFocus());
        QTest::keyClicks(text, QStringLiteral("x"));
        QTest::keyClick(text, Qt::Key_Tab);
        QCOMPARE(doc->bindingAt(0, QStringLiteral("F13")).value(QStringLiteral("value")).toString(), QStringLiteral("x"));
        toggle->click();
        QVERIFY(!settings->showAllKeys());
        QVERIFY(view->indexOf(QStringLiteral("F13")) >= 0);
        QVERIFY(!view->keys()[size_t(view->indexOf(QStringLiteral("F13")))].absent);
        QCOMPARE(view->indexOf(QStringLiteral("Numpad0")), -1);
        doc->undo();
        QCOMPARE(view->indexOf(QStringLiteral("F13")), -1);
    }

    // Every field of the key panel shows the selected key only (no text or code points of the key before); a modifier
    // key gets an explanation instead of the binding editor (SPEC §19: no binding on a modifier), its position
    // fields stay editable.
    void modifierKeyPanel()
    {
        page()->setSelected(QStringLiteral("KeyQ"));
        QLineEdit *text = field("bindingText");
        QLineEdit *cp = field("bindingCodePoints");
        QVERIFY(!cp->text().isEmpty());
        page()->setSelected(QStringLiteral("KeyE"));
        page()->setSelected(QStringLiteral("ShiftRight"));
        QVERIFY(text->text().isEmpty());
        QVERIFY(cp->text().isEmpty());
        QVERIFY2(cp->placeholderText().startsWith(QStringLiteral("e.g.")), qPrintable(cp->placeholderText()));
        auto *note = win->findChild<QLabel *>(QStringLiteral("modifierNote"));
        QVERIFY(note && note->isVisible());
        QVERIFY(!win->findChild<QWidget *>(QStringLiteral("bindingKind"))->isVisible());
        QVERIFY(!text->isVisible());
        QVERIFY(!cp->isVisible());
        QVERIFY(field("scanCode")->isVisible() && field("scanCode")->isEnabled());
        QVERIFY(deck()->keys()[size_t(deck()->indexOf(QStringLiteral("ShiftRight")))].tip.contains(QStringLiteral("modifier")));
        page()->setSelected(QStringLiteral("KeyQ"));
        QVERIFY(!note->isVisible());
        QVERIFY(text->isVisible());
        QCOMPARE(text->text(), doc->bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString());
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
