// The main window's shell: menus and their macOS roles, the platform's standard shortcuts, the appearance setting,
// navigation to pages (created when first shown) and the unsaved-changes guard. Dialogs go through the window's
// Asker seam, here with canned answers; on macOS the same test sends ⌘Z, ⇧⌘Z and ⌘, (QKeySequence maps them).
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/asker.h"
#include "ui/mainwindow.h"
#include "ui/page.h"
#include "ui/settingswindow.h"

#include <algorithm>

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using namespace kbl;

// Canned answers; each question is counted.
class FakeAsker : public Asker
{
public:
    Unsaved unsavedAnswer = Unsaved::Cancel;
    QString openAnswer, saveAnswer;
    QStringList openFilters;
    int unsavedAsked = 0, openAsked = 0, saveAsked = 0, errors = 0;
    QString lastSuggested;

    void unsaved(QWidget *, const QString &, std::function<void(Unsaved)> done) override
    {
        ++unsavedAsked;
        done(unsavedAnswer);
    }
    void openFile(QWidget *, const QString &, const QString &, const QStringList &filters, PathDone done) override
    {
        ++openAsked;
        openFilters = filters;
        done(openAnswer);
    }
    void saveFile(QWidget *, const QString &, const QString &suggested, const QStringList &, const QString &,
                  PathDone done) override
    {
        ++saveAsked;
        lastSuggested = suggested;
        done(saveAnswer);
    }
    void folder(QWidget *, const QString &, const QString &, PathDone done) override { done(QString()); }
    void error(QWidget *, const QString &) override { ++errors; }
};

class TestMainWindow : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;
    FakeAsker *asker = nullptr;
    QTemporaryDir tmp;

    static QString data(const char *name)
    {
        return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
    }
    // A copy of a test file in the temporary folder, so saving it changes nothing in the tree.
    QString copy(const char *name)
    {
        const QString to = tmp.filePath(QLatin1String(name));
        QFile::remove(to);
        if (!QFile::copy(data(name), to))
            return {};
        QFile(to).setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        return to;
    }
    void edit() { doc->setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Edited")); }
    QStringList actionTexts() const
    {
        QStringList texts;
        for (QAction *a : win->findChildren<QAction *>())
            texts << a->text().remove(QLatin1Char('&'));
        return texts;
    }
    QAction *action(const char *name) const { return win->findChild<QAction *>(QLatin1String(name)); }
    // The colour the window shows: its palette, or under Mica (Windows; transparent window brush) the application's.
    QColor windowColour() const
    {
        return (win->property("yakbdMica").toBool() ? QApplication::palette() : win->palette()).color(QPalette::Window);
    }
    QString centralName() const
    {
        return win->findChild<QStackedWidget *>(QStringLiteral("central"))->currentWidget()->objectName();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(tmp.isValid());
        qApp->setQuitOnLastWindowClosed(false); // the guard tests close the window and show it again
        AppSettings::setPersistent(false);
        settings = new AppSettings(this);
        settings->setStyleName(qApp->style()->name()); // as main.cpp does: the Fusion palette fallback needs it
        settings->apply();
        doc = new KblDocument(this);
        report = new ReportModel(this);
        schema = new SchemaModel(this);
        cli = new Cli(doc, report, settings, this);
        win = new MainWindow(doc, report, schema, cli, settings);
        auto fake = std::make_unique<FakeAsker>();
        asker = fake.get();
        win->setAsker(std::move(fake));
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
    }

    void emptyStateBeforeOpen()
    {
        QVERIFY(!doc->loaded());
        QCOMPARE(centralName(), QStringLiteral("emptyState"));
        QVERIFY(!action("saveAction")->isEnabled());
        QVERIFY(action("newAction")->isEnabled());
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QCOMPARE(centralName(), QStringLiteral("editor"));
        QVERIFY(win->windowTitle().contains(doc->displayName()));
        QVERIFY(action("saveAction")->isEnabled());
        QCOMPARE(settings->recentFiles().value(0), data("minimal-qwerty.kbl.json"));
    }

    // ⌘Z / Ctrl+Z and ⇧⌘Z / Ctrl+Shift+Z (or the platform's Redo) reach the Edit menu's actions.
    void undoRedoShortcuts()
    {
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        doc->setBinding(0, QStringLiteral("KeyQ"), QStringLiteral("text"), QStringLiteral("x"));
        QVERIFY(doc->canUndo());
        QVERIFY(action("undoAction")->text().startsWith(QLatin1String("&Undo ")));
        win->findChild<QListWidget *>(QStringLiteral("sidebar"))->setFocus(); // no text field: the window's shortcuts apply
        QTest::keySequence(win, QKeySequence(QKeySequence::Undo));
        QTRY_VERIFY(!doc->canUndo());
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString(), QStringLiteral("q"));
        QTest::keySequence(win, QKeySequence(QKeySequence::Redo));
        QTRY_VERIFY(doc->canUndo());
        QCOMPARE(doc->bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString(), QStringLiteral("x"));
        doc->undo();
        QVERIFY(!doc->dirty());
    }

    // Preferences is a window of its own, not modal, from the menu and the status bar's yakbd label.
    void preferencesWindow()
    {
        action("preferencesAction")->trigger();
        auto *prefs = win->findChild<SettingsWindow *>(QStringLiteral("settingsWindow"));
        QVERIFY(prefs);
        QTRY_VERIFY(prefs->isVisible());
        QVERIFY(prefs->isWindow());
        QCOMPARE(prefs->windowModality(), Qt::NonModal);
        QCOMPARE(prefs->windowTitle(), settings->platform() == QLatin1String("macos") ? QStringLiteral("Settings")
                                                                                       : QStringLiteral("Preferences"));
        // Instant apply: the radio button changes the setting.
        prefs->findChild<QAbstractButton *>(QStringLiteral("appearance_dark"))->click();
        QCOMPARE(settings->appearance(), QStringLiteral("dark"));
        settings->setAppearance(QStringLiteral("system"));
        QVERIFY(prefs->findChild<QAbstractButton *>(QStringLiteral("appearance_system"))->isChecked());
        prefs->close();
        QVERIFY(!prefs->isVisible());
        QTest::mouseClick(win->findChild<QAbstractButton *>(QStringLiteral("cliStatus")), Qt::LeftButton);
        QTRY_VERIFY(prefs->isVisible());
        prefs->close();
    }

    // The platform's Preferences shortcut (⌘, on macOS) opens Preferences, where the platform has one.
    void preferencesShortcut()
    {
        const QKeySequence keys = win->findChild<QAction *>(QStringLiteral("preferencesAction"))->shortcut();
#ifdef Q_OS_MACOS
        QVERIFY2(!keys.isEmpty(), "macOS has ⌘, for Settings");
#endif
        if (keys.isEmpty())
            QSKIP("this platform has no standard Preferences shortcut");
        win->activateWindow();
        win->findChild<QListWidget *>(QStringLiteral("sidebar"))->setFocus();
        QTest::keySequence(win, keys);
        auto *prefs = win->findChild<SettingsWindow *>(QStringLiteral("settingsWindow"));
        QTRY_VERIFY(prefs && prefs->isVisible());
        prefs->close();
    }

    // Where Preferences goes: centred over the main window, shrunk to the room the screen has, frame included, and
    // moved inside it. The numbers of a 1600 x 900 screen at 150 % (1067 x 552 available above the taskbar).
    void preferencesFit()
    {
        const QRect avail(0, 0, 1067, 552);
        const QMargins frame(7, 31, 7, 7);
        // Too tall for the screen: as tall as the room under the title bar, inside the screen.
        QRect r = SettingsWindow::fit(QSize(560, 700), QRect(0, 0, 1067, 552), avail, frame);
        QCOMPARE(r.size(), QSize(560, 552 - 31 - 7));
        QVERIFY(avail.contains(r.marginsAdded(frame)));
        // Fits: centred over the main window.
        r = SettingsWindow::fit(QSize(520, 400), QRect(100, 50, 800, 480), avail, frame);
        QCOMPARE(r.size(), QSize(520, 400));
        QCOMPARE(r.center(), QRect(100, 50, 800, 480).center());
        // A main window partly off the bottom right: the window moves back inside.
        r = SettingsWindow::fit(QSize(520, 400), QRect(700, 400, 1100, 700), avail, frame);
        QCOMPARE(r.size(), QSize(520, 400));
        QCOMPARE(r.marginsAdded(frame).bottomRight(), avail.bottomRight());
        // A second screen to the left (negative coordinates): the same rules there.
        const QRect left(-1920, 0, 1920, 1040);
        r = SettingsWindow::fit(QSize(520, 400), QRect(-2000, -50, 600, 400), left, frame);
        QCOMPARE(r.marginsAdded(frame).topLeft(), left.topLeft());
        // Wider than the screen: as wide as the room.
        r = SettingsWindow::fit(QSize(1200, 300), QRect(0, 0, 800, 500), avail, frame);
        QCOMPARE(r.width(), 1067 - 14);
        QVERIFY(avail.contains(r.marginsAdded(frame)));
    }

    // Opened from a main window low on its screen, Preferences still opens within the screen, and what does not fit
    // scrolls: the Updates switch can be scrolled into view.
    void preferencesOnScreen()
    {
        const QRect before = win->geometry();
        const QRect avail = win->screen()->availableGeometry();
        win->move(avail.left() + 40, avail.top() + avail.height() * 2 / 3);
        QApplication::processEvents();
        win->showSettings();
        auto *prefs = win->findChild<SettingsWindow *>(QStringLiteral("settingsWindow"));
        QVERIFY(prefs);
        QTRY_VERIFY(prefs->isVisible());
        QApplication::processEvents();
        qInfo("screen %d,%d %dx%d available; Preferences frame %d,%d %dx%d", avail.x(), avail.y(), avail.width(),
              avail.height(), prefs->frameGeometry().x(), prefs->frameGeometry().y(), prefs->frameGeometry().width(),
              prefs->frameGeometry().height());
        QVERIFY2(avail.contains(prefs->frameGeometry()), "Preferences reaches past the screen's available area");
        auto *scroll = prefs->findChild<QScrollArea *>(QStringLiteral("settingsScroll"));
        auto *box = prefs->findChild<QCheckBox *>(QStringLiteral("checkUpdates"));
        QVERIFY(scroll && box);
        scroll->ensureWidgetVisible(box);
        QApplication::processEvents();
        const QRect shown = QRect(box->mapTo(scroll->viewport(), QPoint()), box->size());
        QVERIFY(scroll->viewport()->rect().contains(shown));
        if (scroll->widget()->height() <= scroll->viewport()->height())
            QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
        prefs->close();
        win->setGeometry(before);
    }

    // The menus carry the titles the documentation quotes, and the roles that put About, Settings and Quit into
    // the macOS application menu.
    void menuTitles()
    {
        QStringList menus;
        for (QAction *a : win->menuBar()->actions())
            menus << a->text().remove(QLatin1Char('&'));
        QCOMPARE(menus, (QStringList{QStringLiteral("File"), QStringLiteral("Edit"), QStringLiteral("View"),
                                     QStringLiteral("Layout"), QStringLiteral("Help")}));
        const QStringList texts = actionTexts();
        for (const char *t : {"About YAKBD Editor", "Problems Panel", "Validate", "Open Recent", "Follow System"})
            QVERIFY2(texts.contains(QLatin1String(t)) || win->findChild<QMenu *>(QStringLiteral("recentMenu"))->title()
                                                                 .remove(QLatin1Char('&')) == QLatin1String(t),
                     qPrintable(QLatin1String(t) + QStringLiteral(" not in ") + texts.join(QLatin1Char('|'))));
        QCOMPARE(action("aboutAction")->menuRole(), QAction::AboutRole);
        QCOMPARE(action("preferencesAction")->menuRole(), QAction::PreferencesRole);
        QCOMPARE(action("quitAction")->menuRole(), QAction::QuitRole);
#ifdef Q_OS_MACOS
        QVERIFY(texts.contains(QStringLiteral("Settings…")));
        QVERIFY(texts.contains(QStringLiteral("Quit")));
#else
        QVERIFY(texts.contains(QStringLiteral("Preferences…")));
#endif
    }

    // Light and dark: the Appearance setting changes the window's palette at once (no restart), and the View ›
    // Appearance items follow it.
    void appearanceSwitchesLive()
    {
        action("appearance_dark")->trigger();
        QCOMPARE(settings->appearance(), QStringLiteral("dark"));
        QVERIFY(settings->dark());
        QTRY_VERIFY(windowColour().lightness() < 128);
        settings->setAppearance(QStringLiteral("light"));
        QVERIFY(!settings->dark());
        QTRY_VERIFY(windowColour().lightness() > 128);
        QVERIFY(action("appearance_light")->isChecked());
        QVERIFY(!action("appearance_dark")->isChecked());
        settings->setAppearance(QStringLiteral("system"));
        QVERIFY(action("appearance_system")->isChecked());
    }

    void pageForPointer_data()
    {
        QTest::addColumn<QString>("pointer");
        QTest::addColumn<bool>("touch");
        QTest::addColumn<QString>("page");
        QTest::newRow("binding") << "/hardware/layers/0/bindings/KeyQ" << false << "keyboard";
        QTest::newRow("position") << "/positions/KeyQ" << false << "keyboard";
        QTest::newRow("touch row") << "/touch/0/layers/0/rows/1/0" << true << "touch";
        QTest::newRow("flicks") << "/flicks/a" << true << "touch";
        QTest::newRow("keys with touch") << "/keys/a" << true << "touch";
        QTest::newRow("keys without touch") << "/keys/a" << false << "json";
        QTest::newRow("dead key") << "/deadKeys/acute" << false << "deadkeys";
        QTest::newRow("metadata") << "/metadata/name" << false << "metadata";
        QTest::newRow("settings") << "/settings/capsLock" << false << "settings";
        QTest::newRow("windows") << "/targets/windows/dllName" << false << "windows";
        QTest::newRow("macos") << "/targets/macos" << false << "macos";
        QTest::newRow("xkb") << "/targets/xkb/name" << false << "xkb";
        QTest::newRow("android") << "/targets/android/x" << false << "android";
        QTest::newRow("androidime") << "/targets/androidime/x" << false << "androidime";
        QTest::newRow("ios") << "/targets/ios/x" << false << "ios";
        QTest::newRow("chromeos") << "/targets/chromeos/x" << false << "chromeos";
        QTest::newRow("keyman") << "/targets/keyman/x" << false << "keyman";
        QTest::newRow("qmk") << "/targets/qmk/keys/0" << false << "qmk";
        QTest::newRow("kanata") << "/targets/kanata/keys" << false << "kanata";
        QTest::newRow("hostLayout") << "/hostLayout/characters" << false << "hostLayout";
        QTest::newRow("via") << "/targets/via/vendorId" << false << "via";
        QTest::newRow("unknown output") << "/targets/other/x" << false << "json";
        QTest::newRow("klc") << "/targets/klc/x" << false << "klc";
        QTest::newRow("dof") << "/targets/dof/board" << false << "dof";
        QTest::newRow("other") << "/kbl" << false << "json";
    }
    // The router: each part of the document has one page.
    void pageForPointer()
    {
        QFETCH(QString, pointer);
        QFETCH(bool, touch);
        QFETCH(QString, page);
        QCOMPARE(MainWindow::pageKeyFor(doc->splitPointer(pointer), touch), page);
    }

    // navigate() shows the page and hands it the pointer; pages are created when first shown, not before.
    void navigateCreatesPagesLazily()
    {
        QVERIFY(win->openPath(data("latin-altgr-deadkeys.kbl.json")));
        QVERIFY(!win->pageIfCreated(QStringLiteral("windows")));
        QVERIFY(win->showPage(QStringLiteral("windows")));
        QVERIFY(win->pageIfCreated(QStringLiteral("windows")));
        QVERIFY(!win->showPage(QStringLiteral("ios"))); // the file does not add iOS: no page
        QVERIFY(!win->pageIfCreated(QStringLiteral("ios")));
        QVERIFY(!win->showPage(QStringLiteral("nosuchpage")));
        const bool deadKeysExisted = win->pageIfCreated(QStringLiteral("deadkeys"));
        doc->navigate(QStringLiteral("/deadKeys/acute"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("deadkeys"));
        QVERIFY(deadKeysExisted || win->pageIfCreated(QStringLiteral("deadkeys")));
        auto *placeholder = qobject_cast<PlaceholderPage *>(win->pageIfCreated(QStringLiteral("deadkeys")));
        if (placeholder) // a real page shows the selection its own way (its own tests)
            QCOMPARE(placeholder->selected(), QStringLiteral("/deadKeys/acute"));
        auto *stack = win->findChild<QStackedWidget *>(QStringLiteral("pages"));
        QCOMPARE(stack->currentWidget(), win->pageIfCreated(QStringLiteral("deadkeys")));
        // Clicking a navigation item shows its page.
        auto *nav = win->findChild<QListWidget *>(QStringLiteral("sidebar"));
        QCOMPARE(nav->count(), 6 + int(Cli::outputs().size()) + 1); // core pages, Host Layout, the outputs, JSON
        nav->setCurrentRow(nav->count() - 1);
        QCOMPARE(win->currentPageKey(), QStringLiteral("json"));
        QCOMPARE(nav->item(nav->count() - 1)->text(), QStringLiteral("JSON"));
        QVERIFY(nav->isRowHidden(nav->count() - 3)); // akl: not added
        QVERIFY(!nav->isRowHidden(nav->count() - 1));
    }

    // File › New: the core only. The sidebar shows the core pages and JSON, no output and no Host Layout; Add Build
    // Target… sits under the list; Build, Pin and Export have nothing to act on.
    void newHasNoTargetPages()
    {
        asker->unsavedAnswer = Asker::Unsaved::Discard;
        action("newAction")->trigger();
        QVERIFY(doc->loaded());
        QVERIFY(doc->addedTargets().isEmpty());
        auto *nav = win->findChild<QListWidget *>(QStringLiteral("sidebar"));
        QStringList shown;
        for (int i = 0; i < nav->count(); ++i)
            if (!nav->isRowHidden(i))
                shown << nav->item(i)->text();
        QCOMPARE(shown, (QStringList{QStringLiteral("Keyboard"), QStringLiteral("Touch Layout"), QStringLiteral("Dead Keys"),
                                     QStringLiteral("Metadata"), QStringLiteral("Behaviour"), QStringLiteral("JSON")}));
        for (const QVariant &o : Cli::outputs())
            QVERIFY(!win->showPage(o.toMap().value(QStringLiteral("member")).toString()));
        QVERIFY(!win->showPage(QStringLiteral("hostLayout")));
        auto *add = win->findChild<QToolButton *>(QStringLiteral("addTargetButton"));
        QVERIFY(add && add->isVisible() && add->isEnabled());
        QVERIFY(add->text().remove(QLatin1Char('&')).startsWith(QLatin1String("Add Build Target")));
        for (const char *a : {"compileAction", "pinAction", "installerAction", "removeTargetAction"})
            QVERIFY2(!action(a)->isEnabled(), a);
        QVERIFY(!win->findChild<QMenu *>(QStringLiteral("exportMenu"))->isEnabled());
        QVERIFY(!win->findChild<QMenu *>(QStringLiteral("targetMenu"))->isEnabled());
        // Added (here on the document itself), the page shows; undone, it hides again.
        QVERIFY(doc->addTarget(QStringLiteral("xkb")));
        QVERIFY(win->showPage(QStringLiteral("xkb")));
        doc->undo();
        QVERIFY(!win->showPage(QStringLiteral("xkb")));
        QVERIFY(win->currentPageKey() != QLatin1String("xkb"));
    }

    // View › Problems Panel shows and hides the panel.
    void problemsToggle()
    {
        QVERIFY(doc->loaded());
        auto *panel = win->findChild<QWidget *>(QStringLiteral("problemsPanel"));
        QVERIFY(panel && panel->isVisible());
        action("problemsAction")->trigger();
        QVERIFY(!panel->isVisible());
        action("problemsAction")->trigger();
        QVERIFY(panel->isVisible());
    }

    // New with unsaved changes asks first: Cancel keeps the document, Discard drops the changes.
    void guardCancelAndDiscard()
    {
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        const QString path = doc->filePath();
        edit();
        QVERIFY(doc->dirty());
        QVERIFY(win->isWindowModified());
        asker->unsavedAsked = 0;
        asker->unsavedAnswer = Asker::Unsaved::Cancel;
        action("newAction")->trigger();
        QCOMPARE(asker->unsavedAsked, 1);
        QCOMPARE(doc->filePath(), path);
        QVERIFY(doc->dirty());
        action("closeAction")->trigger();
        QCOMPARE(asker->unsavedAsked, 2);
        QVERIFY(doc->loaded());
        asker->unsavedAnswer = Asker::Unsaved::Discard;
        action("newAction")->trigger();
        QCOMPARE(asker->unsavedAsked, 3);
        QVERIFY(doc->loaded());
        QVERIFY(doc->filePath().isEmpty());
        QVERIFY(doc->dirty()); // a new layout counts as unsaved until it has a file
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QCOMPARE(asker->unsavedAsked, 3); // openPath itself does not ask: its callers guard
        // Nothing unsaved: no question.
        action("closeAction")->trigger();
        QCOMPARE(asker->unsavedAsked, 3);
        QVERIFY(!doc->loaded());
        QCOMPARE(centralName(), QStringLiteral("emptyState"));
    }

    // Save in the question writes the file, then the command runs (Open asks for the file after that).
    void guardSaveThenOpen()
    {
        const QString file = copy("minimal-qwerty.kbl.json");
        QVERIFY(win->openPath(file));
        edit();
        asker->unsavedAnswer = Asker::Unsaved::Save;
        asker->openAsked = 0;
        asker->openAnswer = data("latin-altgr-deadkeys.kbl.json");
        action("openAction")->trigger();
        QCOMPARE(asker->openAsked, 1);
        QCOMPARE(doc->filePath(), data("latin-altgr-deadkeys.kbl.json"));
        KblDocument saved;
        QVERIFY(saved.open(file));
        QCOMPARE(saved.valueAt(QStringLiteral("/metadata/name")).toString(), QStringLiteral("Edited"));
        // A cancelled Open dialog changes nothing.
        asker->openAnswer.clear();
        action("openAction")->trigger();
        QCOMPARE(asker->openAsked, 2);
        QCOMPARE(doc->filePath(), data("latin-altgr-deadkeys.kbl.json"));
    }

    // The default Open filter shows any .json: a browser saves a second download as "Name.kbl (1).json".
    // The navigation list takes the application palette after every light/dark switch and paints no fill of its own
    // (tst_winshell checks the same under WinUI3Style, where the list kept its first palette).
    void navigationFollowsAppearance()
    {
        auto *nav = win->findChild<QListWidget *>(QStringLiteral("sidebar"));
        QVERIFY(!nav->viewport()->autoFillBackground());
        for (const char *mode : {"dark", "light", "system"}) {
            settings->setAppearance(QLatin1String(mode));
            QTRY_COMPARE(nav->palette().color(QPalette::Text), QApplication::palette().color(QPalette::Text));
            QCOMPARE(nav->palette().color(QPalette::Base), QApplication::palette().color(QPalette::Base));
        }
    }

    void openFilterShowsDownloadCopies()
    {
        asker->openAnswer.clear();
        action("openAction")->trigger();
        QVERIFY(!asker->openFilters.isEmpty());
        const QString first = asker->openFilters.first();
        const QStringList patterns = first.mid(first.indexOf(u'(') + 1).chopped(1).split(u' ');
        const QString name = QStringLiteral("NordicPlus.kbl (1).json");
        QVERIFY2(std::any_of(patterns.begin(), patterns.end(),
                             [&](const QString &p) { return QDir::match(p, name); }),
                 qPrintable(first));
        QTemporaryDir dir;
        const QString path = dir.filePath(name);
        QVERIFY(QFile::copy(data("minimal-qwerty.kbl.json"), path));
        QVERIFY(win->openPath(path));
        QCOMPARE(doc->filePath(), path);
    }

    // Save for a layout that has no file yet asks for a name (the suffix is added), then the command runs; a
    // cancelled Save As cancels the command.
    void guardSaveUntitled()
    {
        action("newAction")->trigger();
        QVERIFY(doc->filePath().isEmpty());
        edit();
        asker->unsavedAnswer = Asker::Unsaved::Save;
        asker->saveAsked = 0;
        asker->saveAnswer.clear();
        action("closeAction")->trigger();
        QCOMPARE(asker->saveAsked, 1);
        QVERIFY(doc->loaded());
        QVERIFY(doc->dirty());
        asker->saveAnswer = tmp.filePath(QStringLiteral("untitled"));
        action("closeAction")->trigger();
        QCOMPARE(asker->saveAsked, 2);
        QVERIFY(!doc->loaded());
        KblDocument saved;
        QVERIFY(saved.open(tmp.filePath(QStringLiteral("untitled.kbl.json"))));
        QCOMPARE(saved.valueAt(QStringLiteral("/metadata/name")).toString(), QStringLiteral("Edited"));
        QCOMPARE(settings->recentFiles().value(0), tmp.filePath(QStringLiteral("untitled.kbl.json")));
    }

    // Closing the window with unsaved changes asks too: Cancel keeps it open, Discard closes it.
    void guardWindowClose()
    {
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        edit();
        asker->unsavedAsked = 0;
        asker->unsavedAnswer = Asker::Unsaved::Cancel;
        QVERIFY(!win->close());
        QCOMPARE(asker->unsavedAsked, 1);
        QVERIFY(win->isVisible());
        asker->unsavedAnswer = Asker::Unsaved::Discard;
        win->close();
        QCOMPARE(asker->unsavedAsked, 2);
        QTRY_VERIFY(!win->isVisible());
        QVERIFY(doc->dirty()); // closing the window does not touch the document
        doc->undo();
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QVERIFY(win->close()); // nothing unsaved: closes without asking
        QCOMPARE(asker->unsavedAsked, 2);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
    }

    // A file that cannot be opened reports through the seam, not a blocking box.
    void openErrorGoesThroughSeam()
    {
        asker->errors = 0;
        QVERIFY(!win->openPath(tmp.filePath(QStringLiteral("missing.kbl.json"))));
        QCOMPARE(asker->errors, 1);
        QVERIFY(!win->findChild<QLabel *>(QStringLiteral("statusText"))->text().isEmpty());
    }

    // About opens without blocking and names the version.
    void aboutBox()
    {
        action("aboutAction")->trigger();
        auto *box = win->findChild<QMessageBox *>(QStringLiteral("aboutBox"));
        QVERIFY(box);
        QTRY_VERIFY(box->isVisible());
        QVERIFY(box->text().contains(settings->version()));
        box->close();
    }

    // The real dialogs return at once (never exec()) and answer through the callback, once.
    void dialogAskerDoesNotBlock()
    {
        DialogAsker real;
        QList<Asker::Unsaved> answers;
        real.unsaved(win, QStringLiteral("x"), [&](Asker::Unsaved a) { answers << a; });
        QVERIFY(answers.isEmpty());
        auto *box = win->findChild<QMessageBox *>(QStringLiteral("unsavedBox"));
        QVERIFY(box);
        box->button(QMessageBox::Discard)->click();
        QTRY_COMPARE(answers, QList<Asker::Unsaved>{Asker::Unsaved::Discard});
        QStringList paths;
        real.openFile(win, QStringLiteral("Open Layout"), tmp.path(), {}, [&](const QString &p) { paths << p; });
        QVERIFY(paths.isEmpty());
        auto *dialog = win->findChild<QDialog *>(QStringLiteral("openDialog"));
        QVERIFY(dialog);
        dialog->reject();
        QTRY_COMPARE(paths, QStringList{QString()});
    }

    // The Problems panel starts at the height it was dragged to last (kept in the settings), and a drag keeps the new one.
    void problemsPanelKeepsItsHeight()
    {
        AppSettings s;
        s.setProblemsHeight(260);
        KblDocument d;
        ReportModel r;
        SchemaModel sc;
        Cli c(&d, &r, &s);
        MainWindow w(&d, &r, &sc, &c, &s);
        w.resize(1200, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        d.newDocument();
        auto *panel = w.findChild<QWidget *>(QStringLiteral("problemsPanel"));
        auto *split = qobject_cast<QSplitter *>(panel->parentWidget());
        QVERIFY(split);
        QTRY_COMPARE(panel->height(), 260);
        split->setSizes({split->height() - 300, 300});
        emit split->splitterMoved(split->sizes().first(), 1);
        QCOMPARE(s.problemsHeight(), panel->height());
        QVERIFY(qAbs(s.problemsHeight() - 300) <= split->handleWidth());
    }

    void cleanupTestCase()
    {
        delete win; // before the objects it reads
        win = nullptr;
    }
};

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
