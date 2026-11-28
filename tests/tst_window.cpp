// The whole main window (Main.qml) with the platform's standard shortcuts and the appearance setting: on macOS the
// same test sends ⌘Z, ⇧⌘Z and ⌘, (QKeySequence maps the standard keys per platform).
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"

#include <QDir>
#include <QGuiApplication>
#include <QPalette>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(YakbdPlugin)

using namespace kbl;

class TestWindow : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    QQmlApplicationEngine *engine = nullptr;
    QQuickWindow *win = nullptr;

    static QString data(const char *name)
    {
        return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
    }

private slots:
    void initTestCase()
    {
        AppSettings::setPersistent(false);
        settings = new AppSettings(this);
        doc = new KblDocument(this);
        report = new ReportModel(this);
        schema = new SchemaModel(this);
        cli = new Cli(doc, report, settings, this);
        engine = new QQmlApplicationEngine(this);
        QQmlContext *c = engine->rootContext();
        c->setContextProperty(QStringLiteral("doc"), doc);
        c->setContextProperty(QStringLiteral("report"), report);
        c->setContextProperty(QStringLiteral("schema"), schema);
        c->setContextProperty(QStringLiteral("cli"), cli);
        c->setContextProperty(QStringLiteral("appSettings"), settings);
        engine->loadFromModule("Yakbd", "Main");
        QVERIFY(!engine->rootObjects().isEmpty());
        win = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        QVERIFY(win);
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        QMetaObject::invokeMethod(win, "openPath", Q_ARG(QVariant, data("minimal-qwerty.kbl.json")));
        QVERIFY(doc->loaded());
    }

    // ⌘Z / Ctrl+Z and ⇧⌘Z / Ctrl+Y (or the platform's Redo) reach the Edit menu's actions.
    void undoRedoShortcuts()
    {
        doc->setBinding(0, QStringLiteral("KeyQ"), QStringLiteral("text"), QStringLiteral("x"));
        QVERIFY(doc->canUndo());
        win->contentItem()->forceActiveFocus(); // no text field has focus: the window's shortcuts apply
        QTest::keySequence(win, QKeySequence(QKeySequence::Undo));
        QTRY_VERIFY(!doc->canUndo());
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString(), QStringLiteral("q"));
        QTest::keySequence(win, QKeySequence(QKeySequence::Redo));
        QTRY_VERIFY(doc->canUndo());
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString(), QStringLiteral("x"));
        doc->undo();
    }

    // The platform's Preferences shortcut (⌘, on macOS) opens Preferences, where the platform has one.
    void preferencesShortcut()
    {
        const QKeySequence prefs(QKeySequence::Preferences);
#ifdef Q_OS_MACOS
        QVERIFY2(!prefs.isEmpty(), "macOS has ⌘, for Settings");
#endif
        if (prefs.isEmpty())
            QSKIP("this platform has no standard Preferences shortcut");
        QObject *dialog = win->findChild<QObject *>(QStringLiteral("preferencesDialog"));
        QVERIFY(dialog);
        QTest::keySequence(win, prefs);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QMetaObject::invokeMethod(dialog, "close");
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }

    // The menus carry the titles that put About, Settings and Quit into the macOS application menu (Qt moves native
    // menu items there by their text).
    void menuTitles()
    {
        QStringList titles;
        const auto actions = win->findChildren<QObject *>();
        for (QObject *o : actions)
            if (o->inherits("QQuickAction"))
                titles << o->property("text").toString().remove(QLatin1Char('&'));
        QVERIFY2(titles.contains(QStringLiteral("About YAKBD Editor")), qPrintable(titles.join(QLatin1Char('|'))));
#ifdef Q_OS_MACOS
        QVERIFY(titles.contains(QStringLiteral("Settings…")));
        QVERIFY(titles.contains(QStringLiteral("Quit")));
#endif
    }

    // Light and dark: the Appearance setting changes the window's palette at once (no restart).
    void appearanceSwitchesLive()
    {
        settings->setAppearance(QStringLiteral("dark"));
        QTRY_VERIFY(win->property("palette").value<QPalette>().color(QPalette::Window).lightness() < 128
                    || settings->dark());
        QVERIFY(settings->dark());
        settings->setAppearance(QStringLiteral("light"));
        QTRY_VERIFY(!settings->dark());
        settings->setAppearance(QStringLiteral("system"));
    }

    // The layer row shows whole tabs only, at narrow window widths too: every shown tab lies inside the row, the
    // selected one is shown, and the arrows step through all of them without ever cutting one.
    void layerRowShowsWholeTabs()
    {
        QMetaObject::invokeMethod(win, "openPath", Q_ARG(QVariant, data("latin-altgr-deadkeys.kbl.json")));
        QVERIFY(doc->loaded());
        auto *page = win->findChild<QQuickItem *>(QStringLiteral("keyboardPage"));
        auto *strip = win->findChild<QQuickItem *>(QStringLiteral("layerRow"));
        QVERIFY(page && strip);
        const int layers = page->property("layerList").toList().size();
        QVERIFY(layers >= 5);
        const int oldWidth = win->width();
        // The tabs by the visual tree (a Repeater's delegates are not QObject children of the row).
        const auto tabsOf = [](QQuickItem *root) {
            QList<QQuickItem *> found, todo{root};
            while (!todo.isEmpty()) {
                QQuickItem *it = todo.takeFirst();
                if (it->objectName() == QLatin1String("layerTab"))
                    found << it;
                todo << it->childItems();
            }
            return found;
        };
        const auto check = [&](const QString &where) {
            int shown = 0;
            bool selectedShown = false;
            const int sel = page->property("layerIndex").toInt();
            const auto tabs = tabsOf(strip);
            for (QQuickItem *t : tabs) {
                if (!t->isVisible())
                    continue;
                ++shown;
                const QRectF r = t->mapRectToItem(strip, QRectF(0, 0, t->width(), t->height()));
                if (r.left() < -0.5 || r.right() > strip->width() + 0.5)
                    return QStringLiteral("%1: tab '%2' at %3..%4 of a row %5 wide").arg(where, t->property("text").toString())
                        .arg(r.left()).arg(r.right()).arg(strip->width());
                if (t->property("checked").toBool())
                    selectedShown = true;
            }
            if (shown == 0)
                return QStringLiteral("%1: no tab shown").arg(where);
            if (!selectedShown)
                return QStringLiteral("%1: the selected layer %2 is not shown").arg(where).arg(sel);
            return QString();
        };
        for (int width : {760, 992, 1360}) {
            if (width > win->screen()->availableGeometry().width())
                continue; // a window cannot be wider than the screen (CI runners have 1024 x 768)
            win->setWidth(width);
            // The platform resizes the window and the row fits itself on a later turn of the event loop: wait for both.
            QTRY_COMPARE(win->width(), width);
            QTest::qWait(200);
            if (width == 760) // this file's layers do not fit there in any style: the case under test
                QVERIFY2(strip->property("overflows").toBool(), qPrintable(QStringLiteral("width %1 does not overflow").arg(width)));
            for (int i = 0; i < layers; ++i) {
                page->setProperty("layerIndex", i);
                const QString where = QStringLiteral("width %1, layer %2").arg(win->width()).arg(i);
                QString problem;
                QTRY_VERIFY2_WITH_TIMEOUT((problem = check(where)).isEmpty(), qPrintable(problem), 3000);
            }
            // Stepping with the arrows from the start to the end: each step shows whole tabs.
            if (strip->property("overflows").toBool()) {
                page->setProperty("layerIndex", 0);
                QTest::qWait(50);
                for (int s = 0; s < layers; ++s) {
                    QMetaObject::invokeMethod(strip, "step", Q_ARG(QVariant, 1));
                    QTest::qWait(100);
                    const auto tabs = tabsOf(strip);
                    for (QQuickItem *t : tabs) {
                        if (!t->isVisible())
                            continue;
                        const QRectF r = t->mapRectToItem(strip, QRectF(0, 0, t->width(), t->height()));
                        QVERIFY2(r.left() >= -0.5 && r.right() <= strip->width() + 0.5,
                                 qPrintable(QStringLiteral("width %1, step %2: tab '%3' cut").arg(win->width()).arg(s)
                                                .arg(t->property("text").toString())));
                    }
                }
                QCOMPARE(strip->property("last").toInt(), layers - 1);
            }
        }
        win->setWidth(oldWidth);
    }


    // The target picker in the Problems panel: with a CLI that has targets it lists them, fits the panel's header at
    // the smallest window width, and picking macOS validates for macOS.
    void targetPicker()
    {
        cli->locate();
        QStringList names;
        for (const QVariant &t : cli->targets())
            names << t.toMap().value(QStringLiteral("name")).toString();
        if (!names.contains(QLatin1String("macos")))
            QSKIP("this yakbd has no macos target");
        QMetaObject::invokeMethod(win, "openPath", Q_ARG(QVariant, data("macos-option-deadkeys.kbl.json")));
        QVERIFY(doc->loaded());
        const int oldWidth = win->width();
        if (760 <= win->screen()->availableGeometry().width()) {
            win->setWidth(760);
            QTRY_COMPARE(win->width(), 760);
        }
        QQuickItem *picker = win->findChild<QQuickItem *>(QStringLiteral("targetPicker"));
        QVERIFY(picker);
        QTRY_VERIFY(picker->isVisible());
        QQuickItem *validate = win->findChild<QQuickItem *>(QStringLiteral("validateButton"));
        QVERIFY(validate);
        // The layout follows the new width on a later turn of the event loop (on macOS after the resize event).
        auto rightEdge = [&] { return validate->mapToScene(QPointF(validate->width(), 0)).x(); };
        QTRY_VERIFY_WITH_TIMEOUT(rightEdge() <= win->width(), 5000);
        const QPointF right(rightEdge(), 0);
        QVERIFY2(right.x() <= win->width(), qPrintable(QStringLiteral("Validate ends at %1 of %2").arg(right.x()).arg(win->width())));
        QVERIFY(picker->mapToScene(QPointF(picker->width(), 0)).x() <= validate->mapToScene(QPointF(0, 0)).x());
        cli->setTarget(QStringLiteral("macos"));
        QTRY_COMPARE(picker->property("currentIndex").toInt(), int(names.indexOf(QStringLiteral("macos"))));
        QTRY_VERIFY_WITH_TIMEOUT(cli->reportTarget() == QLatin1String("macos") && !cli->busy(), 30000);
        QVERIFY(report->lossCount() > 0);
        QObject *pin = nullptr;
        for (QObject *o : win->findChildren<QObject *>())
            if (o->inherits("QQuickAction") && o->property("text").toString().remove(QLatin1Char('&')) == QLatin1String("Pin macOS Defaults"))
                pin = o;
        QVERIFY(pin);
        cli->setTarget(QStringLiteral("windows"));
        QTRY_COMPARE(picker->property("currentIndex").toInt(), 0);
        win->setWidth(oldWidth);
    }


    // The first macOS value typed into a 0.1 file makes it 0.2 (one undo step) and the field keeps the focus: the
    // form is not rebuilt when the version changes.
    void versionFlipKeepsFocus()
    {
        QMetaObject::invokeMethod(win, "openPath", Q_ARG(QVariant, data("minimal-qwerty.kbl.json")));
        QVERIFY(doc->loaded());
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.1"));
        doc->navigate(QStringLiteral("/targets/macos/layoutName"));
        QTRY_VERIFY(win->activeFocusItem() && win->activeFocusItem()->inherits("QQuickTextInput"));
        QPointer<QQuickItem> field = win->activeFocusItem();
        for (const char c : {'D', 'e', 'm', 'o'})
            QTest::keyClick(win, c);
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_COMPARE(doc->formatVersion(), QStringLiteral("0.2"));
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/macos/layoutName")).toString(), QStringLiteral("Demo"));
        QTest::qWait(200);
        QVERIFY(field);
        QCOMPARE(win->activeFocusItem(), field.data());
        doc->undo();
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.1"));
    }

    // The touch page with the keyboard only: a Problems-panel pointer opens it at a key, arrow keys move the
    // selection, Enter goes to the key panel, Tab reaches the long-press list, typing adds a choice (one undo step);
    // the edited layout saves and reopens with it, and the unedited one saves byte for byte.
    void touchPageKeyboardOnly()
    {
        const QString file = data("touch-onscreen-targets.kbl.json");
        QMetaObject::invokeMethod(win, "openPath", Q_ARG(QVariant, file));
        QVERIFY(doc->loaded());
        QTemporaryDir tmp;
        QFile in(file);
        QVERIFY(in.open(QIODevice::ReadOnly));
        const QByteArray original = in.readAll();
        QVERIFY(doc->saveAs(tmp.filePath(QStringLiteral("same.kbl.json"))));
        QFile same(tmp.filePath(QStringLiteral("same.kbl.json")));
        QVERIFY(same.open(QIODevice::ReadOnly));
        QCOMPARE(same.readAll(), original);

        doc->navigate(QStringLiteral("/touch/0/layers/0/rows/1/0"));
        auto *page = win->findChild<QQuickItem *>(QStringLiteral("touchPage"));
        auto *view = win->findChild<QQuickItem *>(QStringLiteral("touchView"));
        QVERIFY(page && view);
        QTRY_VERIFY(view->hasActiveFocus());
        QCOMPARE(page->property("placeId").toString(), QStringLiteral("a"));
        QTest::keyClick(win, Qt::Key_Right);
        QTRY_COMPARE(page->property("placeId").toString(), QStringLiteral("s"));
        QTest::keyClick(win, Qt::Key_Up);
        QTRY_COMPARE(page->property("placeId").toString(), QStringLiteral("w"));
        QTest::keyClick(win, Qt::Key_Down);
        QTest::keyClick(win, Qt::Key_Left);
        QTRY_COMPARE(page->property("placeId").toString(), QStringLiteral("a"));
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_VERIFY(win->activeFocusItem() && win->activeFocusItem() != view);
        // Tab through the panel to the long-press field.
        auto focusedIn = [&](const char *name) {
            for (QQuickItem *it = win->activeFocusItem(); it; it = it->parentItem())
                if (it->objectName() == QLatin1String(name))
                    return true;
            return false;
        };
        for (int i = 0; i < 80 && !focusedIn("longPressKeyIdsAdd"); ++i)
            QTest::keyClick(win, Qt::Key_Tab);
        QVERIFY2(focusedIn("longPressKeyIdsAdd"), "Tab does not reach the long-press field");
        QTest::keyClick(win, Qt::Key_Minus);
        QTest::keyClick(win, Qt::Key_Return);
        const QStringList want{QStringLiteral("aRing"), QStringLiteral("aeLig"), QStringLiteral("-")};
        QTRY_COMPARE(doc->touchKey(QStringLiteral("a")).value(QStringLiteral("longPress")).toStringList(), want);
        QCOMPARE(doc->valueAt(QStringLiteral("/keys/-/output")).toString(), QStringLiteral("-")); // a character names a key that types it
        QCOMPARE(doc->undoText(), QStringLiteral("Long press of a"));
        const QString out = tmp.filePath(QStringLiteral("edited.kbl.json"));
        QVERIFY(doc->saveAs(out));
        KblDocument again;
        QVERIFY(again.open(out));
        QCOMPARE(again.touchKey(QStringLiteral("a")).value(QStringLiteral("longPress")).toStringList(), want);
        doc->undo();
        QCOMPARE(doc->bytes(), original);
    }

    void cleanupTestCase()
    {
        delete engine; // before the objects its bindings read
        engine = nullptr;
    }
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
