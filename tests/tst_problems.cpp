// The Problems panel and the Layout menu: the target picker and Layout › Target agree, the report's tabs filter it,
// an entry that points into the file shows that part of the document, the report goes stale on a change and is
// checked again shortly after, and Build asks for a folder or one file as the tool says its build is. Runs the real
// yakbd (skipped without one); dialogs go through the window's Asker seam with canned answers.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/asker.h"
#include "ui/mainwindow.h"
#include "ui/page.h"
#include "ui/problemspanel.h"
#include "ui/settingswindow.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QProcess>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStyle>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>

using namespace kbl;

class FakeAsker : public Asker
{
public:
    QString folderAnswer, saveAnswer;
    int folderAsked = 0, saveAsked = 0;
    QString lastSuggested, lastSuffix;
    QStringList lastFilters;

    int unsavedAsked = 0;
    Unsaved unsavedAnswer = Unsaved::Discard;

    void unsaved(QWidget *, const QString &, std::function<void(Unsaved)> done) override
    {
        ++unsavedAsked;
        done(unsavedAnswer);
    }
    void openFile(QWidget *, const QString &, const QString &, const QStringList &, PathDone done) override { done({}); }
    void saveFile(QWidget *, const QString &, const QString &suggested, const QStringList &filters, const QString &suffix,
                  PathDone done) override
    {
        ++saveAsked;
        lastSuggested = suggested;
        lastFilters = filters;
        lastSuffix = suffix;
        done(saveAnswer);
    }
    void folder(QWidget *, const QString &, const QString &, PathDone done) override
    {
        ++folderAsked;
        done(folderAnswer);
    }
    void error(QWidget *, const QString &) override {}
};

class TestProblems : public QObject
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
    QAction *action(const char *name) const { return win->findChild<QAction *>(QLatin1String(name)); }
    template <typename T> T *child(const char *name) const { return win->findChild<T *>(QLatin1String(name)); }
    QStringList targetNames() const
    {
        QStringList names;
        for (const QVariant &t : cli->targets())
            names << t.toMap().value(QStringLiteral("name")).toString();
        return names;
    }
    // Waits until no check is pending or running.
    bool settled(int ms = 30000)
    {
        auto *soon = child<QTimer>("validateSoon");
        return QTest::qWaitFor([&] { return !cli->busy() && !soon->isActive(); }, ms);
    }
    bool openChecked(const char *name)
    {
        if (!win->openPath(data(name)))
            return false;
        QSignalSpy spy(cli, &Cli::finished);
        return spy.wait(30000) && spy.first().value(0).toString() == QLatin1String("validate") && settled();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(tmp.isValid());
        AppSettings::setPersistent(false);
        settings = new AppSettings(this);
        settings->setStyleName(qApp->style()->name());
        settings->apply();
        doc = new KblDocument(this);
        report = new ReportModel(this);
        schema = new SchemaModel(this);
        cli = new Cli(doc, report, settings, this);
        cli->locate();
        win = new MainWindow(doc, report, schema, cli, settings);
        auto fake = std::make_unique<FakeAsker>();
        asker = fake.get();
        win->setAsker(std::move(fake));
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
    }

    // The Layout menu holds Target, Add and Remove Target, then the commands; with no layout open they are off.
    void layoutMenu()
    {
        auto *menu = child<QMenu>("layoutMenu");
        QVERIFY(menu);
        QStringList texts;
        for (QAction *a : menu->actions())
            if (!a->isSeparator())
                texts << a->text().remove(QLatin1Char('&'));
        QCOMPARE(texts.mid(0, 3), (QStringList{QStringLiteral("Target"), QStringLiteral("Add Build Target…"), QStringLiteral("Remove Target…")}));
        QCOMPARE(texts.mid(3, 3), (QStringList{QStringLiteral("Validate"), QStringLiteral("Pin Defaults"),
                                               QStringLiteral("Derive Touch Layout from Hardware")}));
        QCOMPARE(texts.mid(6), (QStringList{QStringLiteral("Build Layout…"), QStringLiteral("Build Installer or Archive…")}));
        QCOMPARE(action("compileAction")->shortcut(), QKeySequence(QStringLiteral("Ctrl+B")));
        QCOMPARE(action("installerAction")->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+B")));
        for (const char *a : {"validateAction", "pinAction", "deriveAction", "compileAction", "installerAction",
                              "addTargetAction", "removeTargetAction"})
            QVERIFY2(!action(a)->isEnabled(), a);
        // Layout › Target lists the build targets the file adds: none without a file.
        QVERIFY(child<QMenu>("targetMenu")->actions().isEmpty());
        QVERIFY(!child<QMenu>("targetMenu")->isEnabled());
        // Preferences no longer has runtimes: every target's build is what the tool writes on its own.
        action("preferencesAction")->trigger();
        auto *prefs = win->findChild<SettingsWindow *>(QStringLiteral("settingsWindow"));
        QVERIFY(prefs);
        for (QLineEdit *e : prefs->findChildren<QLineEdit *>())
            QVERIFY2(!e->objectName().startsWith(QLatin1String("runtime")), qPrintable(e->objectName()));
        prefs->close();
    }

    // Layout › Target and the picker beside Validate list the build targets the file adds (the picker shows from two);
    // the commands' names follow one pick; a new pick checks the layout again for that target.
    void targetPicker()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(targetNames().contains(QLatin1String("macos")));
        QVERIFY(openChecked("macos-option-deadkeys.kbl.json"));
        win->resize(760, win->height());
        auto *picker = child<QComboBox>("targetPicker");
        auto *validate = child<QToolButton>("validateButton");
        QVERIFY(picker && validate);
        // One added target: it is the target, no picker; Layout › Target lists it alone.
        QCOMPARE(cli->target(), QStringLiteral("macos"));
        QCOMPARE(cli->reportTarget(), QStringLiteral("macos"));
        QVERIFY(!picker->isVisible());
        QCOMPARE(child<QMenu>("targetMenu")->actions().size(), 1);
        QVERIFY(action("target_macos")->isChecked());
        QVERIFY(!action("target_windows"));
        // Windows added: it is picked and checked; both are listed.
        QSignalSpy checked(cli, &Cli::finished);
        win->addTarget(QStringLiteral("windows"));
        QCOMPARE(cli->target(), QStringLiteral("windows"));
        QTRY_VERIFY_WITH_TIMEOUT(cli->reportTarget() == QLatin1String("windows") && settled(), 30000);
        const QStringList names{QStringLiteral("windows"), QStringLiteral("macos")};
        QCOMPARE(child<QMenu>("targetMenu")->actions().size(), 2);
        QTRY_VERIFY(picker->isVisible());
        QTRY_VERIFY(validate->mapTo(win, QPoint(validate->width(), 0)).x() <= win->width());
        QVERIFY(picker->mapTo(win, QPoint(picker->width(), 0)).x() <= validate->mapTo(win, QPoint(0, 0)).x());
        QCOMPARE(picker->count(), names.size());

        // Picked in the menu: the picker follows, the report is stale until the new check is in.
        action("target_macos")->trigger();
        QCOMPARE(cli->target(), QStringLiteral("macos"));
        QCOMPARE(picker->currentData().toString(), QStringLiteral("macos"));
        QVERIFY(report->stale());
        QCOMPARE(child<QLabel>("reportState")->text(), QStringLiteral("changed since the last check"));
        QTRY_VERIFY_WITH_TIMEOUT(cli->reportTarget() == QLatin1String("macos") && settled(), 30000);
        QVERIFY(!report->stale());
        QVERIFY(report->lossCount() > 0);
        QCOMPARE(action("pinAction")->text().remove(QLatin1Char('&')), QStringLiteral("Pin macOS Defaults"));
        QCOMPARE(action("compileAction")->text().remove(QLatin1Char('&')), QStringLiteral("Build macOS Layout…"));
        QVERIFY(action("pinAction")->isEnabled());

        // Picked in the picker: the menu follows.
        picker->setCurrentIndex(picker->findData(QStringLiteral("windows")));
        emit picker->activated(picker->currentIndex());
        QCOMPARE(cli->target(), QStringLiteral("windows"));
        QVERIFY(action("target_windows")->isChecked());
        QVERIFY(!action("target_macos")->isChecked());
        QVERIFY(settled());
        QCOMPARE(cli->reportTarget(), QStringLiteral("windows"));
    }

    // The tabs filter the report and show their counts; Output shows what the editor ran.
    void tabsFilterAndOutput()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        auto *tabs = child<QTabBar>("problemsTabs");
        QCOMPARE(tabs->count(), 5);
        const QStringList filters = ProblemsPanel::filters();
        for (int i = 0; i < 4; ++i) {
            tabs->setCurrentIndex(i);
            QCOMPARE(report->filter(), filters[i]);
            QVERIFY(child<QTreeView>("problemsList")->isVisible() || child<QLabel>("problemsEmpty")->isVisible());
        }
        QVERIFY(report->defaultCount() > 0);
        QCOMPARE(tabs->tabText(2), QStringLiteral("Defaults (%1)").arg(report->defaultCount()));
        tabs->setCurrentIndex(3);
        QCOMPARE(child<QTreeView>("problemsList")->model()->rowCount(), report->total());
        tabs->setCurrentIndex(4);
        auto *output = child<QPlainTextEdit>("outputLog");
        QVERIFY(output->isVisible());
        QVERIFY(output->toPlainText().contains(QLatin1String("$ yakbd validate")));
        tabs->setCurrentIndex(0);
        QCOMPARE(report->filter(), QStringLiteral("problems"));
    }

    // Enter or a double-click on an entry that points into the file shows its part of the document.
    void problemsNavigateIntoPages()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        child<QTabBar>("problemsTabs")->setCurrentIndex(2); // Defaults: each names the field that overrides it
        auto *list = child<QTreeView>("problemsList");
        QTRY_VERIFY(list->isVisible());
        int row = -1;
        for (int i = 0; i < report->rowCount() && row < 0; ++i)
            if (report->index(i).data(ReportModel::NavigableRole).toBool())
                row = i;
        QVERIFY2(row >= 0, "no entry points into the file");
        const QString pointer = report->index(row).data(ReportModel::PointerRole).toString();
        const QString page = MainWindow::pageKeyFor(doc->splitPointer(pointer), doc->exists(QStringLiteral("/touch")));
        win->showPage(QStringLiteral("json") == page ? QStringLiteral("metadata") : QStringLiteral("json"));
        QVERIFY(win->currentPageKey() != page);
        list->setFocus();
        list->setCurrentIndex(list->model()->index(row, 1));
        QTest::keyClick(list, Qt::Key_Return);
        QCOMPARE(win->currentPageKey(), page);
        if (auto *placeholder = qobject_cast<PlaceholderPage *>(win->pageIfCreated(page)))
            QCOMPARE(placeholder->selected(), pointer);
        // A double-click does the same.
        win->showPage(QStringLiteral("json") == page ? QStringLiteral("metadata") : QStringLiteral("json"));
        const QRect cell = list->visualRect(list->model()->index(row, 1));
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, cell.center()); // the view acts on the cell it saw pressed
        QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, cell.center());
        QCOMPARE(win->currentPageKey(), page);
        child<QTabBar>("problemsTabs")->setCurrentIndex(0);
    }

    // A change makes the report stale and is checked shortly after; so is the result of Pin.
    void staleThenValidateSoon()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        QVERIFY(report->total() > 0);
        QVERIFY(!report->stale());
        QSignalSpy finished(cli, &Cli::finished);
        doc->setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Changed"));
        QVERIFY(report->stale());
        QVERIFY(child<QTimer>("validateSoon")->isActive());
        QTRY_VERIFY_WITH_TIMEOUT(finished.size() >= 1 && settled(), 30000);
        QCOMPARE(finished.first().value(0).toString(), QStringLiteral("validate"));
        QVERIFY(!report->stale());
        // Pin writes the defaults into the file; the check after it sees them.
        finished.clear();
        const int defaults = report->defaultCount();
        QVERIFY(defaults > 0);
        action("pinAction")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(finished.size() >= 2 && settled(), 30000);
        QCOMPARE(finished.at(0).value(0).toString(), QStringLiteral("pin"));
        QVERIFY2(finished.at(0).value(1).toBool(), qPrintable(finished.at(0).value(2).toString()));
        QCOMPARE(finished.at(1).value(0).toString(), QStringLiteral("validate"));
        QVERIFY(report->defaultCount() < defaults);
        // Closing the layout drops a pending check.
        doc->setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Again"));
        QVERIFY(child<QTimer>("validateSoon")->isActive());
        doc->undo();
        win->findChild<QAction *>(QStringLiteral("closeAction"))->trigger();
        QVERIFY(!doc->loaded());
        QVERIFY(!child<QTimer>("validateSoon")->isActive());
    }

    // Build asks for a folder or for one file, as the tool says each target's build is; Build Installer/Archive for
    // one file with the tool's suffix. A cancelled dialog runs nothing.
    void buildAsksFolderOrFile()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        QSignalSpy finished(cli, &Cli::finished);
        for (const QVariant &v : cli->targets()) {
            const QVariantMap t = v.toMap();
            const QString name = t.value(QStringLiteral("name")).toString();
            if (!doc->hasTarget(name))
                win->addTarget(name); // Layout › Target lists the added ones
            action(qPrintable(QStringLiteral("target_") + name))->trigger();
            QVERIFY(settled());
            finished.clear();
            asker->folderAsked = asker->saveAsked = 0;
            action("compileAction")->trigger();
            if (t.value(QStringLiteral("compileOutput")).toString() == QLatin1String("file")) {
                QCOMPARE(asker->saveAsked, 1);
                QVERIFY(asker->lastSuggested.endsWith(t.value(QStringLiteral("compileSuffix")).toString()));
            } else {
                QCOMPARE(asker->folderAsked, 1);
            }
            if (t.value(QStringLiteral("installer")).toBool()) {
                QVERIFY(action("installerAction")->isEnabled());
                asker->saveAsked = 0;
                action("installerAction")->trigger();
                QCOMPARE(asker->saveAsked, 1);
                const QString suffix = t.value(QStringLiteral("installerSuffix")).toString();
                QVERIFY2(asker->lastSuggested.endsWith(QStringLiteral("minimal-qwerty") + suffix), qPrintable(asker->lastSuggested));
                QCOMPARE(asker->lastSuffix, suffix.mid(1));
                QVERIFY(suffix.isEmpty() || asker->lastFilters.first().contains(QLatin1Char('*') + suffix));
            } else {
                QVERIFY(!action("installerAction")->isEnabled());
            }
            QVERIFY(!cli->busy());
            QCOMPARE(finished.size(), 0);
        }
        // Windows, for real: the DLLs land in the folder picked.
        action("target_windows")->trigger();
        QVERIFY(settled());
        const QString out = tmp.filePath(QStringLiteral("dlls"));
        QDir().mkpath(out);
        asker->folderAnswer = out;
        finished.clear();
        action("compileAction")->trigger();
        asker->folderAnswer.clear();
        QVERIFY(finished.wait(60000));
        QCOMPARE(finished.first().value(0).toString(), QStringLiteral("compile"));
        QVERIFY2(finished.first().value(1).toBool(), qPrintable(finished.first().value(2).toString()));
        QVERIFY(!QDir(out).isEmpty());
        QVERIFY(settled());
    }

    // Build Installer starts in Downloads although a file was opened (Open's folder is not an output folder), and
    // after an installer is built, in the folder it was written to.
    void installerFolder()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        action("target_windows")->trigger();
        QVERIFY(settled());
        QCOMPARE(settings->lastFolder(), settings->folderOf(data("minimal-qwerty.kbl.json")));
        const QString downloads = AppSettings::chooseFolder({}, QCoreApplication::applicationDirPath(),
                                                            QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
        asker->saveAsked = 0;
        action("installerAction")->trigger();
        QCOMPARE(asker->saveAsked, 1);
        QCOMPARE(settings->folderOf(asker->lastSuggested), downloads);
        const QString out = tmp.filePath(QStringLiteral("installers"));
        QVERIFY(QDir().mkpath(out));
        const QString suffix = cli->targetInfo().value(QStringLiteral("installerSuffix")).toString();
        asker->saveAnswer = out + QStringLiteral("/minimal-qwerty") + suffix;
        QSignalSpy finished(cli, &Cli::finished);
        action("installerAction")->trigger();
        asker->saveAnswer.clear();
        QVERIFY(finished.wait(120000));
        QVERIFY2(finished.first().value(1).toBool(), qPrintable(finished.first().value(2).toString()));
        QVERIFY(settled());
        action("installerAction")->trigger();
        QCOMPARE(settings->folderOf(asker->lastSuggested), out);
        QVERIFY(settings->startFolder(QStringLiteral("build")) != out); // each output dialog its own
    }

    // A file with a partial keyboardType ({"type": 4}) or an empty one ({}) gets the CLI's "required" errors; the
    // selected entry offers Fix, which repairs the object in one undo step, and the file then validates.
    void fixRequiredMembers()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        const QString obj = QStringLiteral("/targets/windows/keyboardType");
        const struct {
            const char *json;
            const char *fix;
        } cases[] = {{"{\"type\": 4}", "Fix: Add subType 0"}, {"{}", "Fix: Remove the empty keyboardType"}};
        for (const auto &c : cases) {
            {
                KblDocument file;
                QVERIFY(file.open(data("minimal-qwerty.kbl.json")));
                QVERIFY(file.setJsonAt(obj, QLatin1String(c.json)).isEmpty());
                QVERIFY(file.saveAs(tmp.filePath(QStringLiteral("partial.kbl.json"))));
            }
            QVERIFY(win->openPath(tmp.filePath(QStringLiteral("partial.kbl.json"))));
            QSignalSpy spy(cli, &Cli::finished);
            QVERIFY(spy.wait(30000) && settled());
            QVERIFY(report->errorCount() > 0);
            child<QTabBar>("problemsTabs")->setCurrentIndex(0);
            auto *list = child<QTreeView>("problemsList");
            auto *fix = child<QToolButton>("fixButton");
            QVERIFY(list && fix);
            int row = -1;
            for (int i = 0; i < report->rowCount() && row < 0; ++i)
                if (report->index(i).data(ReportModel::PointerRole).toString() == obj)
                    row = i;
            QVERIFY2(row >= 0, c.json);
            list->setCurrentIndex(list->model()->index(row, 1));
            QTRY_VERIFY(fix->isVisible());
            QCOMPARE(fix->text(), QLatin1String(c.fix));
            const int n = doc->undoStack()->index();
            fix->click();
            QCOMPARE(doc->undoStack()->index(), n + 1);
            QVERIFY(doc->fixFor(obj).isEmpty());
            if (doc->exists(obj)) {
                QCOMPARE(doc->valueAt(obj + QStringLiteral("/type")).toInt(), 4);
                QCOMPARE(doc->valueAt(obj + QStringLiteral("/subType")).toInt(), 0);
            }
            QVERIFY(spy.wait(30000) && settled()); // the change is checked again
            QCOMPARE(report->errorCount(), 0);
            QVERIFY(!fix->isVisible());
        }
    }

    // Two positions naming the Num Lock key (targets.windows.keys) get the CLI's windows.keyNameShared error at the
    // second name, which leads to the Windows page; a Fix the CLI's detail carries is one undo step.
    void fixSharedKeyName()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        {
            KblDocument file;
            QVERIFY(file.open(data("minimal-qwerty.kbl.json")));
            QVERIFY(file.setJsonAt(QStringLiteral("/positions/NumLock"), QStringLiteral("{\"scanCode\": \"45\"}")).isEmpty());
            QVERIFY(file.setJsonAt(QStringLiteral("/positions/Pause"), QStringLiteral("{\"scanCode\": \"E11D\"}")).isEmpty());
            QVERIFY(file.setJsonAt(QStringLiteral("/positions/scE045"), QStringLiteral("{\"scanCode\": \"E045\"}")).isEmpty());
            QVERIFY(file.setJsonAt(QStringLiteral("/targets/windows/keys/NumLock"), QStringLiteral("{\"name\": \"PAUSE\"}")).isEmpty());
            QVERIFY(file.setJsonAt(QStringLiteral("/targets/windows/keys/scE045"), QStringLiteral("{\"name\": \"NUM LOCK\"}")).isEmpty());
            QVERIFY(file.saveAs(tmp.filePath(QStringLiteral("old-names.kbl.json"))));
        }
        QVERIFY(win->openPath(tmp.filePath(QStringLiteral("old-names.kbl.json"))));
        QSignalSpy spy(cli, &Cli::finished);
        QVERIFY(spy.wait(30000) && settled());
        child<QTabBar>("problemsTabs")->setCurrentIndex(0);
        auto *list = child<QTreeView>("problemsList");
        auto *fix = child<QToolButton>("fixButton");
        QVERIFY(list && fix);
        int row = -1;
        for (int i = 0; i < report->rowCount() && row < 0; ++i)
            if (report->index(i).data(ReportModel::KindRole).toString().endsWith(QLatin1String(".keyNameShared")))
                row = i;
        QVERIFY2(row >= 0, "no keyNameShared");
        QCOMPARE(report->index(row).data(ReportModel::PointerRole).toString(), QStringLiteral("/targets/windows/keys/scE045/name"));
        list->setCurrentIndex(list->model()->index(row, 1));
        doc->navigate(report->index(row).data(ReportModel::PointerRole).toString());
        QCOMPARE(win->currentPageKey(), QStringLiteral("windows"));
        if (!fix->isVisible())
            return; // this yakbd's detail has no fix
        const int n = doc->undoStack()->index();
        fix->click();
        QCOMPARE(doc->undoStack()->index(), n + 1);
        QVERIFY(!doc->exists(QStringLiteral("/targets/windows/keys/scE045/name")));
    }

    // Derive is offered only where a target derives touch layouts and the file has hardware layers but no touch.
    void deriveOnlyWithoutTouch()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        QCOMPARE(action("deriveAction")->isEnabled(), !cli->deriveTarget().isEmpty());
        QVERIFY(openChecked("touch-qwerty.kbl.json"));
        QVERIFY(!action("deriveAction")->isEnabled());
    }

    // A DLL holds no Windows language: after its import the Problems panel keeps an info note (through the checks
    // that follow) that leads to the langId field, and drops it once the file has one. With the registry's
    // candidates in the CLI's report, the note names them.
    void importNotesUnknownLanguage()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(settled());
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(cli->program(), {QStringLiteral("compile"), QStringLiteral("-q"), QStringLiteral("-target"), QStringLiteral("x64"),
                                 QStringLiteral("-o"), tmp.filePath(QStringLiteral("dll")), data("minimal-qwerty.kbl.json")});
        QVERIFY(p.waitForFinished(60000));
        QVERIFY2(p.exitCode() == 0, p.readAll().constData());
        QDirIterator it(tmp.filePath(QStringLiteral("dll")), {QStringLiteral("*.dll")}, QDir::Files, QDirIterator::Subdirectories);
        QVERIFY(it.hasNext());
        const QString dll = it.next();
        const QString ptr = QStringLiteral("/targets/windows/registration/langId");
        auto noteRow = [this] {
            for (int i = 0; i < report->rowCount(); ++i)
                if (report->index(i).data(ReportModel::MessageRole).toString().startsWith(QLatin1String("Windows language not known")))
                    return i;
            return -1;
        };
        QSignalSpy finished(cli, &Cli::finished);
        win->importFile(QStringLiteral("dll"), dll); // File › Import › Windows layout DLL
        QVERIFY(finished.wait(30000));
        QCOMPARE(finished.first().value(0).toString(), QStringLiteral("import"));
        QCOMPARE(doc->addedTargets(), QStringList{QStringLiteral("windows")}); // the source member only
        QVERIFY(!doc->exists(ptr));
        QVERIFY(report->hasNote());
        // The conversion's own entries stay in the lists through the check that follows (until the file is saved).
        const auto imported = [this] {
            return std::count_if(report->entries().begin(), report->entries().end(),
                                 [](const ReportEntry &e) { return e.fromImport; });
        };
        const auto fromConversion = imported();
        QVERIFY(fromConversion > 0); // a DLL holds no registration data, at least
        QVERIFY(settled());
        QCOMPARE(report->source(), QStringLiteral("validate"));
        QCOMPARE(imported(), fromConversion);
        child<QTabBar>("problemsTabs")->setCurrentIndex(0);
        // yakbd reports at the field itself (0.6 to 0.9 installer.supplies, from 0.10.1 windows.langIdMissing, both
        // warnings): the note, which says no more, yields.
        int warned = -1;
        QString severity = QStringLiteral("info");
        for (int i = 0; i < report->rowCount(); ++i) {
            const QString kind = report->index(i).data(ReportModel::KindRole).toString();
            if (kind == QLatin1String("installer.supplies") || kind == QLatin1String("windows.langIdMissing")) {
                warned = i;
                severity = QStringLiteral("warning");
            }
        }
        const int row = warned >= 0 ? warned : noteRow();
        QVERIFY(row >= 0);
        QCOMPARE(noteRow() >= 0, warned < 0);
        QCOMPARE(report->index(row).data(ReportModel::SeverityRole).toString(), severity);
        QVERIFY(action("installerAction")->isEnabled());
        QCOMPARE(report->index(row).data(ReportModel::PointerRole).toString(), ptr);
        auto *list = child<QTreeView>("problemsList");
        QTRY_VERIFY(list->isVisible());
        win->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(win));
        list->setFocus();
        list->setCurrentIndex(list->model()->index(row, 1));
        QTest::keyClick(list, Qt::Key_Return);
        QCOMPARE(win->currentPageKey(), QStringLiteral("windows"));
        QTRY_VERIFY(QApplication::focusWidget() && QApplication::focusWidget()->objectName() == ptr);
        doc->setValueAt(ptr, QStringLiteral("0409"));
        QVERIFY(!report->hasNote());
        QCOMPARE(noteRow(), -1);

        // The candidates the CLI found (a canned report).
        doc->removeAt(ptr);
        QVERIFY(report->load(R"({"format": 1, "entries": [{"class": "loss", "severity": "warning",
            "kind": "dll.registrationMissing", "message": "m", "detail": {"registry": {"candidates": [
            {"klid": "00000406", "langId": "0406"}, {"klid": "00000407", "langId": "0407"}]}}}]})", QStringLiteral("import")));
        emit cli->finished(QStringLiteral("import"), true, QString());
        QVERIFY(report->hasNote());
        QVERIFY(report->index(noteRow()).data(ReportModel::MessageRole).toString().endsWith(
            QLatin1String("0406 (KLID 00000406), 0407 (KLID 00000407)")));
        // Another document drops it.
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        QVERIFY(!report->hasNote());
    }

    // When the registry named the DLL under several languages (the CLI's candidates, nothing taken), Fix on the note
    // imports the DLL again with `-langid auto`, after the unsaved-changes guard when the import was edited. What the
    // CLI then takes is its own (without a registry, here or for a DLL Windows does not list, nothing); the note offers
    // it once.
    void langIdAutoFromTheNote()
    {
        if (!cli->available())
            QSKIP("no yakbd");
        QVERIFY(settled());
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(cli->program(), {QStringLiteral("compile"), QStringLiteral("-q"), QStringLiteral("-target"), QStringLiteral("x64"),
                                 QStringLiteral("-o"), tmp.filePath(QStringLiteral("auto")), data("minimal-qwerty.kbl.json")});
        QVERIFY(p.waitForFinished(60000));
        QVERIFY2(p.exitCode() == 0, p.readAll().constData());
        QDirIterator it(tmp.filePath(QStringLiteral("auto")), {QStringLiteral("*.dll")}, QDir::Files, QDirIterator::Subdirectories);
        QVERIFY(it.hasNext());
        const QString dll = it.next();
        QSignalSpy finished(cli, &Cli::finished);
        win->importFile(QStringLiteral("dll"), dll); // File › Import › Windows layout DLL
        QVERIFY(finished.wait(30000));
        QVERIFY(settled());
        QVERIFY(!cli->importedWithLangIdAuto());
        QAction *autoAction = action("langIdAutoAction");
        QVERIFY(autoAction);
        auto *fix = child<QToolButton>("fixButton");
        auto *list = child<QTreeView>("problemsList");
        child<QTabBar>("problemsTabs")->setCurrentIndex(0);
        auto selectNote = [&] {
            for (int i = 0; i < report->rowCount(); ++i)
                if (report->index(i).data(ReportModel::SourceRole).toString() == QLatin1String("editor")) {
                    list->setCurrentIndex(list->model()->index(i, 1));
                    return true;
                }
            return false;
        };
        // The CLI's candidates (a canned report, as only a Windows registry gives them).
        const QByteArray candidates = R"({"format": 1, "entries": [{"class": "loss", "severity": "warning",
            "kind": "dll.registrationMissing", "message": "m", "detail": {"registry": {"candidates": [
            {"klid": "00000409", "langId": "0409", "layoutText": "US"},
            {"klid": "00000404", "langId": "0404", "layoutText": "Chinese (Traditional) - US Keyboard"}]}}}]})";
        QVERIFY(report->load(candidates, QStringLiteral("import")));
        emit cli->finished(QStringLiteral("import"), true, QString());
        QVERIFY(report->hasNote());
        QVERIFY(autoAction->isEnabled());
        QVERIFY(selectNote());
        QTRY_VERIFY(fix->isVisible());
        QCOMPARE(fix->text(), QStringLiteral("Fix: Pick the Language from the Layout"));
        QVERIFY(fix->toolTip().contains(QFileInfo(dll).fileName()));
        QCOMPARE(fix->accessibleName(), fix->text());

        // An edit since the import: the guard asks; Cancel keeps the document and runs nothing.
        settled();
        doc->setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Edited"));
        QVERIFY(selectNote());
        QTRY_VERIFY(fix->isVisible());
        asker->unsavedAnswer = Asker::Unsaved::Cancel;
        const int asked = asker->unsavedAsked;
        cli->clearLog();
        fix->click();
        QCOMPARE(asker->unsavedAsked, asked + 1);
        QVERIFY(!cli->log().contains(QLatin1String("convert")));
        QCOMPARE(doc->valueAt(QStringLiteral("/metadata/name")).toString(), QStringLiteral("Edited"));
        QVERIFY(settled());

        // Discard, clicked while a check runs: the check ends, then the DLL is imported again with -langid auto.
        QVERIFY(report->load(candidates, QStringLiteral("import")));
        emit cli->finished(QStringLiteral("import"), true, QString());
        QVERIFY(autoAction->isEnabled());
        QVERIFY(settled());
        cli->clearLog();
        finished.clear();
        action("validateAction")->trigger();
        QVERIFY(cli->busy());
        QVERIFY(selectNote());
        QTRY_VERIFY(fix->isVisible());
        asker->unsavedAnswer = Asker::Unsaved::Discard;
        fix->click();
        QCOMPARE(asker->unsavedAsked, asked + 2);
        QVERIFY(cli->busy()); // still the check
        QVERIFY(!cli->log().contains(QLatin1String("convert")));
        const auto importDone = [&finished]() -> const QList<QVariant> * {
            for (const QList<QVariant> &f : finished)
                if (f.value(0).toString() == QLatin1String("import"))
                    return &f;
            return nullptr;
        };
        QTRY_VERIFY_WITH_TIMEOUT(importDone(), 30000);
        QVERIFY2(importDone()->value(1).toBool(), qPrintable(importDone()->value(2).toString()));
        QCOMPARE(finished.first().value(0).toString(), QStringLiteral("validate"));
        QVERIFY(cli->importedWithLangIdAuto());
        QVERIFY(cli->log().contains(QLatin1String("convert -report")));
        QVERIFY(cli->log().contains(QLatin1String("-langid auto")));
        QCOMPARE(doc->valueAt(QStringLiteral("/metadata/name")).toString() == QLatin1String("Edited"), false);
        // What the CLI took: the file has a langId exactly when its report says one was taken (dll.registration).
        bool taken = false;
        for (const ReportEntry &e : report->entries())
            if (e.kind == QLatin1String("dll.registration"))
                taken = QJsonDocument::fromJson(e.detail.toUtf8()).object().value(QStringLiteral("registry")).toObject()
                            .value(QStringLiteral("auto")).toBool();
        QCOMPARE(doc->exists(QStringLiteral("/targets/windows/registration/langId")), taken);
        // Offered once: a note after an auto import has no Fix.
        QVERIFY(!autoAction->isEnabled());
        QVERIFY(report->load(candidates, QStringLiteral("import")));
        emit cli->finished(QStringLiteral("import"), true, QString());
        QVERIFY(!autoAction->isEnabled());
        QVERIFY(settled());
        // Another document drops the offer.
        QVERIFY(openChecked("minimal-qwerty.kbl.json"));
        QVERIFY(!autoAction->isEnabled());
    }

    void cleanupTestCase()
    {
        settled();
        delete win;
    }
};

QTEST_MAIN(TestProblems)
#include "tst_problems.moc"
