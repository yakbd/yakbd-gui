// Accessibility of the main window, read through QAccessible as screen readers (UI Automation, VoiceOver, AT-SPI)
// read it: every widget a person can Tab to has a name and a role on every page, Tab reaches them all and leaves
// every page again (no trap), the painted keyboards are lists of named keys with a selection, and the window mirrors
// right to left while the keyboards keep their physical left-to-right geometry.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/mainwindow.h"
#include "ui/views/keydeckview.h"
#include "ui/views/touchdeckview.h"

#include <QAccessible>
#include <QApplication>
#include <QDir>
#include <QAction>
#include <QLineEdit>
#include <QListWidget>
#include <QRegularExpressionValidator>
#include <QStyle>
#include <QStyleHints>
#include <QTest>

using namespace kbl;

// Every page: the core ones, Host Layout, one per output (the test file adds them all), JSON.
static QStringList pages()
{
    QStringList out{QStringLiteral("keyboard"), QStringLiteral("touch"), QStringLiteral("deadkeys"), QStringLiteral("metadata"),
                    QStringLiteral("settings"), QStringLiteral("hostLayout")};
    for (const QVariant &o : Cli::outputs())
        out << o.toMap().value(QStringLiteral("member")).toString();
    return out << QStringLiteral("json");
}

class TestA11y : public QObject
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
    static QString describe(const QWidget *w)
    {
        return QStringLiteral("%1 \"%2\"").arg(QLatin1String(w->metaObject()->className()), w->objectName());
    }
    // What Tab can land on now: visible, enabled, tab-focusable widgets in the window (not inside a closed popup).
    QList<QWidget *> tabbable() const
    {
        QList<QWidget *> out;
        for (QWidget *w : win->findChildren<QWidget *>()) {
            if (!w->isVisible() || !w->isEnabled() || !(w->focusPolicy() & Qt::TabFocus) || w->focusProxy()
                || w->window() != win)
                continue;
            out << w;
        }
        return out;
    }
    // Shows a page; on the keyboard pages a key is selected, so that the key panel's widgets are there too (the
    // touch key a has a long-press list: rows of icon buttons).
    bool show(const QString &page)
    {
        if (!win->showPage(page))
            return false;
        if (auto *hw = win->findChild<KeyDeckView *>(QStringLiteral("keyboardView")); hw && page == QLatin1String("keyboard"))
            hw->setSelected(QStringLiteral("KeyQ"));
        if (auto *t = win->findChild<TouchDeckView *>(QStringLiteral("touchView")); t && page == QLatin1String("touch"))
            t->setSelected(TouchDeckView::placeName(1, 0));
        QApplication::processEvents();
        return true;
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
        win->resize(1280, 800);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        win->activateWindow();
        QTest::qWaitForWindowActive(win); // focus checks need the active window (a desktop may refuse; Tab then skips)
        QAccessible::setActive(true);
        QVERIFY(win->openPath(data("touch-onscreen-targets.kbl.json")));
        for (const QVariant &o : Cli::outputs()) // every output page shows
            doc->addTarget(o.toMap().value(QStringLiteral("member")).toString());
    }

    void cleanupTestCase() { delete win; }

    void everyFocusableWidgetHasANameAndRole_data()
    {
        QTest::addColumn<QString>("page");
        for (const QString &p : pages())
            QTest::newRow(qPrintable(p)) << p;
    }
    void everyFocusableWidgetHasANameAndRole()
    {
        QFETCH(QString, page);
        QVERIFY(show(page));
        QStringList missing;
        int checked = 0;
        for (QWidget *w : tabbable()) {
            QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(w);
            if (!iface) {
                missing << describe(w) + QStringLiteral(" (no interface)");
                continue;
            }
            ++checked;
            const QAccessible::Role role = iface->role();
            if (role == QAccessible::NoRole || role == QAccessible::Client)
                missing << describe(w) + QStringLiteral(" (role %1)").arg(int(role));
            if (iface->text(QAccessible::Name).trimmed().isEmpty())
                missing << describe(w) + QStringLiteral(" (no name)");
        }
        // An output's page holds at least one field and its Remove button.
        QVERIFY2(checked > (doc->hasTarget(page) ? 1 : 3), qPrintable(QStringLiteral("only %1 focusable widgets on %2").arg(checked).arg(page)));
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral("; "))));
    }

    // Tab from the navigation list goes through the page and comes back round without getting stuck, and reaches
    // every focusable widget of the page on the way.
    void tabReachesEverythingAndLeaves_data() { everyFocusableWidgetHasANameAndRole_data(); }
    void tabReachesEverythingAndLeaves()
    {
        if (QGuiApplication::styleHints()->tabFocusBehavior() != Qt::TabFocusAllControls)
            QSKIP("Tab skips controls on this platform's default (macOS keyboard navigation off)");
        QFETCH(QString, page);
        QVERIFY(show(page));
        if (!win->isActiveWindow())
            QSKIP("the desktop did not activate the window, so it has no keyboard focus");
        auto *nav = win->findChild<QListWidget *>(QStringLiteral("sidebar"));
        nav->setFocus(Qt::TabFocusReason);
        QApplication::processEvents();
        QVERIFY(nav->hasFocus());
        QSet<QWidget *> seen;
        bool back = false;
        for (int i = 0; i < 400 && !back; ++i) {
            QWidget *f = QApplication::focusWidget();
            QVERIFY(f);
            QTest::keyClick(f, Qt::Key_Tab);
            QWidget *now = QApplication::focusWidget();
            QVERIFY2(now != f || tabbable().size() == 1,
                     qPrintable(QStringLiteral("Tab is trapped in %1 on %2").arg(describe(f), page)));
            seen.insert(now);
            if (qEnvironmentVariableIsSet("A11Y_TRACE"))
                qInfo("%s", qPrintable(describe(now)));
            back = now == nav;
        }
        QVERIFY2(back, qPrintable(QStringLiteral("Tab never came back to the navigation on %1").arg(page)));
        QStringList unreached;
        for (QWidget *w : tabbable())
            if (!seen.contains(w))
                unreached << describe(w);
        QVERIFY2(unreached.isEmpty(), qPrintable(unreached.join(QStringLiteral("; "))));
    }

    // The painted keyboards: lists of named keys; selecting a key through the accessible selection selects it in
    // the deck (what UI Automation's SelectionItem.Select does).
    void decksAreListsWithASelection()
    {
        QVERIFY(win->showPage(QStringLiteral("keyboard")));
        auto *hw = win->findChild<KeyDeckView *>(QStringLiteral("keyboardView"));
        QVERIFY(hw);
        QAccessibleInterface *list = QAccessible::queryAccessibleInterface(hw);
        QCOMPARE(list->role(), QAccessible::List);
        QVERIFY(list->childCount() > 10);
        QAccessibleSelectionInterface *sel = list->selectionInterface();
        QVERIFY(sel);
        const int q = hw->indexOf(QStringLiteral("KeyQ"));
        QVERIFY(q >= 0);
        QAccessibleInterface *keyQ = list->child(q);
        QVERIFY(keyQ->text(QAccessible::Name).startsWith(QLatin1String("KeyQ")));
        QVERIFY(keyQ->state().selectable);
        QVERIFY(sel->select(keyQ));
        QCOMPARE(hw->selected(), QStringLiteral("KeyQ"));
        QCOMPARE(sel->selectedItemCount(), 1);
        QCOMPARE(sel->selectedItems().value(0), keyQ);
        QVERIFY(keyQ->state().selected);
        QVERIFY(sel->clear());
        QCOMPARE(hw->selected(), QString());

        QVERIFY(win->showPage(QStringLiteral("touch")));
        auto *touch = win->findChild<TouchDeckView *>(QStringLiteral("touchView"));
        QVERIFY(touch);
        QAccessibleInterface *tl = QAccessible::queryAccessibleInterface(touch);
        QVERIFY(tl->childCount() > 10);
        // What the key types first, then where it is.
        const QString name = tl->child(0)->text(QAccessible::Name);
        QCOMPARE(name, touch->keys()[0].label + QStringLiteral(", ") + TouchDeckView::placeName(0, 0));
        QVERIFY(tl->selectionInterface()->select(tl->child(1)));
        QCOMPARE(touch->selected(), TouchDeckView::placeName(0, 1));
    }

    // A half-typed value that cannot be saved yet shows a warning and says so to screen readers; a long value shows
    // its start once the field is left.
    void formFieldStates()
    {
        QLineEdit *number = nullptr;
        for (const QString &p : pages()) {
            QVERIFY(win->showPage(p));
            for (QLineEdit *e : win->findChildren<QLineEdit *>()) {
                auto *v = qobject_cast<const QRegularExpressionValidator *>(e->validator());
                if (e->isVisible() && v && v->regularExpression().pattern().contains(QLatin1String("-?\\d+"))
                    && e->objectName().startsWith(QLatin1Char('/')))
                    number = e;
            }
            if (number)
                break;
        }
        QVERIFY(number);
        number->setFocus();
        number->clear();
        QTest::keyClick(number, Qt::Key_Minus);
        QCOMPARE(number->text(), QStringLiteral("-"));
        auto *warn = number->findChild<QAction *>(number->objectName() + QStringLiteral("#invalid"));
        QVERIFY(warn && warn->isVisible());
        QVERIFY(number->accessibleDescription().startsWith(QLatin1String("Not saved")));
        QTest::keyClick(number, Qt::Key_1);
        QVERIFY(!warn->isVisible());
        QVERIFY(!number->accessibleDescription().startsWith(QLatin1String("Not saved")));
        number->clear();

        QVERIFY(win->showPage(QStringLiteral("metadata")));
        auto *description = win->findChild<QLineEdit *>(QStringLiteral("/metadata/description"));
        QVERIFY(description);
        description->setFocus();
        QTest::keyClicks(description, QString(200, QLatin1Char('x')));
        QVERIFY(description->cursorPosition() > 0);
        win->findChild<QListWidget *>(QStringLiteral("sidebar"))->setFocus();
        QCOMPARE(description->cursorPosition(), 0);
        doc->undo();
    }

    // Right to left: the panes mirror (navigation on the right), the keyboard does not (KeyQ left of KeyW).
    void rightToLeft()
    {
        QVERIFY(win->showPage(QStringLiteral("keyboard")));
        QApplication::setLayoutDirection(Qt::RightToLeft);
        auto *nav = win->findChild<QWidget *>(QStringLiteral("navigationPane"));
        auto *pages = win->findChild<QWidget *>(QStringLiteral("pages"));
        auto *hw = win->findChild<KeyDeckView *>(QStringLiteral("keyboardView"));
        const auto x = [this](QWidget *w) { return w->mapTo(win, QPoint(0, 0)).x(); };
        QTRY_VERIFY2(x(nav) > x(pages), "the navigation pane moves to the right");
        const QRect q = hw->keyRect(hw->indexOf(QStringLiteral("KeyQ"))), w = hw->keyRect(hw->indexOf(QStringLiteral("KeyW")));
        QVERIFY2(q.left() < w.left(), "the keyboard keeps its physical geometry");
        QApplication::setLayoutDirection(Qt::LeftToRight);
        QTRY_VERIFY(x(nav) < x(pages));
    }
};

QTEST_MAIN(TestA11y)
#include "tst_a11y.moc"
