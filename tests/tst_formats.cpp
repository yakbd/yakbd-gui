// The outputs in the window: Layout › Add Build Target… adds one (its page shows, Problems lists its losses), Remove
// takes it away; the QMK page and the Host Layout page with their fills (board from an info.json, host table from a
// layout file, through yakbd pin); builds for qmk and kanata; File › Export of the added formats (VIA, Vial, dof,
// akl.gg); File › Import of a QMK keymap.json (board and host asked), a .dof and an akl.gg .jsonc, each adding its
// source member only; the keyd target (new in 0.13: adding it raises a 0.12 file to 0.13), its build, archive and
// import; Open of anything but a .kbl.json refused. The CLI cases run the real yakbd and skip when it has no qmk (or
// keyd) target; dialogs answer from a queue.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/asker.h"
#include "ui/mainwindow.h"
#include "ui/page.h"
#include "ui/pages/boardsection.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QStyle>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>

using namespace kbl;

class QueueAsker : public Asker
{
public:
    QStringList openAnswers; // taken in order; empty: cancelled
    QStringList openTitles;
    QString saveAnswer;
    QString lastSuggested;
    QStringList lastFilters;

    void unsaved(QWidget *, const QString &, std::function<void(Unsaved)> done) override { done(Unsaved::Discard); }
    void openFile(QWidget *, const QString &title, const QString &, const QStringList &filters, PathDone done) override
    {
        openTitles << title;
        lastFilters = filters;
        done(openAnswers.isEmpty() ? QString() : openAnswers.takeFirst());
    }
    void saveFile(QWidget *, const QString &, const QString &suggested, const QStringList &filters, const QString &,
                  PathDone done) override
    {
        lastSuggested = suggested;
        lastFilters = filters;
        done(saveAnswer);
    }
    QString folderAnswer;
    void folder(QWidget *, const QString &, const QString &, PathDone done) override { done(folderAnswer); }
    void error(QWidget *, const QString &text) override { errors << text; }
    QStringList errors;
    QStringList chooseAnswers; // taken in order; empty: cancelled
    QString chooseTitle;
    QString chooseText;
    QList<Choice> chooseItems;
    bool confirmAnswer = false;
    void choose(QWidget *, const QString &title, const QString &text, const QList<Choice> &items, const QString &,
                std::function<void(const QString &)> done) override
    {
        chooseTitle = title;
        chooseText = text;
        chooseItems = items;
        done(chooseAnswers.isEmpty() ? QString() : chooseAnswers.takeFirst());
    }
    void confirm(QWidget *, const QString &, const QString &, const QString &, std::function<void(bool)> done) override
    {
        done(confirmAnswer);
    }
};

class TestFormats : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;
    QueueAsker *asker = nullptr;
    QTemporaryDir tmp;

    static QString data(const char *name)
    {
        return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
    }
    QAction *action(const char *name) const { return win->findChild<QAction *>(QLatin1String(name)); }
    template <typename T> T *child(const char *name) const { return win->findChild<T *>(QLatin1String(name)); }
    bool settled(int ms = 30000)
    {
        auto *soon = child<QTimer>("validateSoon");
        return QTest::qWaitFor([&] { return !cli->busy() && !soon->isActive(); }, ms);
    }
    // Opens a file (an import runs the CLI) and waits for the check after it.
    bool openSettled(const QString &path)
    {
        return win->openPath(path) && QTest::qWaitFor([&] { return doc->loaded() && !cli->busy(); }, 30000) && settled();
    }
    // Runs an action that starts one CLI command and returns its (op, ok, message).
    QVariantList run(const std::function<void()> &start)
    {
        QSignalSpy finished(cli, &Cli::finished);
        start();
        if (!finished.wait(60000))
            return {};
        return finished.first();
    }
    // YAKBD_SHOTS=<folder>: also save the window as <folder>/<name>.png (evidence of a local run).
    void shot(const char *name) const
    {
        const QString dir = qEnvironmentVariable("YAKBD_SHOTS");
        if (!dir.isEmpty())
            win->grab().save(QDir(dir).filePath(QLatin1String(name) + QStringLiteral(".png")));
    }
    bool qmkCli() const { return cli->available() && cli->hasTarget(QStringLiteral("qmk")); }
    static QJsonObject readJson(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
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
        auto fake = std::make_unique<QueueAsker>();
        asker = fake.get();
        win->setAsker(std::move(fake));
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
    }

    // The pages follow the file's outputs: none shows until it is added (Layout › Add Build Target… lists what is not
    // added, each with what it needs); adding shows its page; Remove Target asks, then deletes it.
    void addAndRemoveTarget()
    {
        QCOMPARE(MainWindow::pageKeyFor({QStringLiteral("targets"), QStringLiteral("qmk")}, false), QStringLiteral("qmk"));
        QCOMPARE(MainWindow::pageKeyFor({QStringLiteral("hostLayout")}, false), QStringLiteral("hostLayout"));
        QCOMPARE(MainWindow::pageKeyFor({QStringLiteral("targets"), QStringLiteral("dof")}, false), QStringLiteral("dof"));
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        QCOMPARE(doc->addedTargets(), QStringList{QStringLiteral("windows")});
        // Not added: the pointer shows on the JSON page.
        win->navigate(QStringLiteral("/targets/qmk/keys"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("json"));
        auto *button = child<QToolButton>("addTargetButton");
        QVERIFY(button && button->isVisible() && button->isEnabled());
        asker->chooseAnswers = {QString()}; // cancelled: nothing changes
        const QByteArray before = doc->bytes();
        button->click();
        QCOMPARE(doc->bytes(), before);
        QCOMPARE(asker->chooseTitle, QStringLiteral("Add Build Target"));
        QStringList offered;
        for (const Asker::Choice &c : asker->chooseItems) {
            offered << c.key;
            QVERIFY2(!c.detail.isEmpty(), qPrintable(c.key));
        }
        QVERIFY(!offered.contains(QStringLiteral("windows")));
        QVERIFY(offered.contains(QStringLiteral("qmk")) && offered.contains(QStringLiteral("dof")));
        QCOMPARE(offered.size(), Cli::outputs().size() - 1);

        asker->chooseAnswers = {QStringLiteral("qmk")};
        action("addTargetAction")->trigger();
        QCOMPARE(doc->addedTargets(), (QStringList{QStringLiteral("windows"), QStringLiteral("qmk")}));
        QCOMPARE(doc->jsonAt(QStringLiteral("/targets/qmk")), QStringLiteral("{}"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("qmk"));
        auto *section = child<BoardSection>("boardSection");
        QVERIFY(section && section->isVisible());
        QCOMPARE(section->boardText(), QStringLiteral("not set"));
        QCOMPARE(child<QPushButton>("boardFill")->isEnabled(), qmkCli());
        win->navigate(QStringLiteral("/hostLayout/characters"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("hostLayout"));
        QCOMPARE(child<BoardSection>("hostSection")->hostText(), QStringLiteral("not set"));
        if (qmkCli()) {
            // The check after adding is for it: Problems lists what QMK loses or lacks.
            QCOMPARE(cli->target(), QStringLiteral("qmk"));
            QVERIFY(settled());
            bool boardMissing = false;
            for (const ReportEntry &e : report->entries())
                boardMissing |= e.kind == QLatin1String("qmk.boardMissing");
            QVERIFY(boardMissing);
            shot("target-added-qmk");
        }
        // Remove: cancelled, nothing; confirmed, the member goes, its page hides, Undo brings it back.
        win->navigate(QStringLiteral("/targets/qmk"));
        QVERIFY(action("removeTargetAction")->isEnabled());
        asker->confirmAnswer = false;
        action("removeTargetAction")->trigger();
        QVERIFY(doc->hasTarget(QStringLiteral("qmk")));
        asker->confirmAnswer = true;
        action("removeTargetAction")->trigger();
        QVERIFY(!doc->hasTarget(QStringLiteral("qmk")));
        QVERIFY(win->currentPageKey() != QLatin1String("qmk"));
        doc->undo();
        QVERIFY(doc->hasTarget(QStringLiteral("qmk")));
        doc->undo();
        QCOMPARE(doc->bytes(), before);
        QVERIFY(settled());
    }

    // A board of several layout macros needs one named in the section: the tool's message names them and nothing
    // changes; named, with a keyboard name, the fill takes both.
    void fillNeedsTheLayoutMacro()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target");
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        win->addTarget(QStringLiteral("qmk"));
        QVERIFY(settled());
        const QByteArray before = doc->bytes();
        asker->openAnswers = {data("qmk-board-two.info.json")};
        QVariantList r = run([&] { child<QPushButton>("boardFill")->click(); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("fill"));
        QVERIFY(!r.value(1).toBool());
        QVERIFY2(r.value(2).toString().contains(QStringLiteral("LAYOUT_a")) && r.value(2).toString().contains(QStringLiteral("LAYOUT_b")),
                 qPrintable(r.value(2).toString()));
        QCOMPARE(doc->bytes(), before);
        QVERIFY(settled());
        auto *macro = child<QLineEdit>("boardLayoutMacro");
        auto *keyboard = child<QLineEdit>("boardKeyboard");
        QVERIFY(macro && keyboard && macro->isVisible());
        QTest::keyClicks(macro, QStringLiteral("LAYOUT_b"));
        QTest::keyClicks(keyboard, QStringLiteral("test/two"));
        asker->openAnswers = {data("qmk-board-two.info.json")};
        r = run([&] { child<QPushButton>("boardFill")->click(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/qmk/layout")).toString(), QStringLiteral("LAYOUT_b"));
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/qmk/keyboard")).toString(), QStringLiteral("test/two"));
        QCOMPARE(doc->countAt(QStringLiteral("/targets/qmk/keys")), 4);
        QVERIFY(!macro->isModified());
        QCOMPARE(macro->text(), QStringLiteral("LAYOUT_b"));
        QVERIFY(settled());
    }

    // Board and host table filled through yakbd pin: only the filled members come back, as one undo step; the VIA ids
    // only when the file adds VIA; undo takes all of it away.
    void fillBoardAndHost()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target");
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        win->addTarget(QStringLiteral("qmk"));
        QVERIFY(settled());
        const QByteArray added = doc->bytes();
        asker->openAnswers = {data("qmk-board.info.json")};
        QVariantList r = run([&] { child<QPushButton>("boardFill")->click(); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("fill"));
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.12"));
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/qmk/layout")).toString(), QStringLiteral("LAYOUT_test"));
        QCOMPARE(doc->countAt(QStringLiteral("/targets/qmk/keys")), 10);
        QVERIFY(!doc->exists(QStringLiteral("/targets/via"))); // not added: its ids stay out
        QVERIFY(!doc->exists(QStringLiteral("/targets/kanata")));
        QVERIFY(!doc->exists(QStringLiteral("/targets/qmk/keyboard"))); // not in an info.json: the person types it
        QVERIFY(!doc->exists(QStringLiteral("/targets/qmk/keymap")));  // pin's default choices stay out
        QVERIFY(!doc->exists(QStringLiteral("/targets/qmk/onLoss")));
        for (int i = 0; i < 10; ++i)
            QVERIFY(!doc->exists(QStringLiteral("/targets/qmk/keys/%1/keycode").arg(i)));
        QVERIFY(doc->exists(QStringLiteral("/positions/ShiftLeft"))); // a board position the file lacked
        QCOMPARE(child<BoardSection>("boardSection")->boardText(), QStringLiteral("LAYOUT_test, 10 key(s)"));
        QVERIFY(doc->undoText().contains(QStringLiteral("qmk-board.info.json")));
        QVERIFY(settled());
        doc->undo();
        QCOMPARE(doc->bytes(), added);
        QVERIFY(!doc->exists(QStringLiteral("/positions/ShiftLeft")));
        // With VIA added, the fill takes its vendor id too.
        win->addTarget(QStringLiteral("via"));
        QVERIFY(settled());
        asker->openAnswers = {data("qmk-board.info.json")};
        r = run([&] { child<QPushButton>("boardFill")->click(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/via/vendorId")).toString(), QStringLiteral("0xFEED"));
        QVERIFY(settled());

        // The host table from a layout file (here a .kbl.json: its layers), on the Host Layout page.
        win->navigate(QStringLiteral("/hostLayout"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("hostLayout"));
        asker->openAnswers = {data("minimal-qwerty.kbl.json")};
        r = run([&] { child<QPushButton>("hostFill")->click(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(doc->countAt(QStringLiteral("/hostLayout/characters")) > 20);
        QVERIFY(child<BoardSection>("hostSection")->hostText().contains(QStringLiteral("character")));
        QVERIFY(!doc->exists(QStringLiteral("/targets/kanata")));
        QVERIFY(settled());
        win->navigate(QStringLiteral("/targets/qmk/keys"));
        shot("qmk-filled");

        // The keyboard name lifts qmk.boardMissing.
        action("target_qmk")->trigger();
        QVERIFY(settled());
        doc->setValueAt(QStringLiteral("/targets/qmk/keyboard"), QStringLiteral("test/board"), QStringLiteral("Set keyboard"));
        QVERIFY(settled());
        r = run([&] { cli->validate(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
    }

    // keymap.json and .kbd through Layout › Build; File › Export lists the added formats only.
    void buildAndExport()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target");
        QVERIFY(doc->exists(QStringLiteral("/targets/qmk/keyboard")));
        QVERIFY(!action("target_kanata")); // not added: not in Layout › Target
        win->addTarget(QStringLiteral("kanata"));
        QVERIFY(settled());
        action("target_qmk")->trigger();
        QVERIFY(settled());
        asker->saveAnswer = tmp.filePath(QStringLiteral("test.keymap.json"));
        QVariantList r = run([&] { action("compileAction")->trigger(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(asker->lastSuggested.endsWith(QStringLiteral(".json")));
        const QJsonObject keymap = readJson(asker->saveAnswer);
        QCOMPARE(keymap.value(QStringLiteral("layout")).toString(), QStringLiteral("LAYOUT_test"));
        QCOMPARE(keymap.value(QStringLiteral("layers")).toArray().first().toArray().size(), 10);
        QVERIFY(settled());

        action("target_kanata")->trigger();
        QVERIFY(settled());
        asker->saveAnswer = tmp.filePath(QStringLiteral("test.kbd"));
        r = run([&] { action("compileAction")->trigger(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QFile kbd(asker->saveAnswer);
        QVERIFY(kbd.open(QIODevice::ReadOnly) && kbd.readAll().contains("(defsrc"));
        QVERIFY(settled());

        auto *menu = child<QMenu>("exportMenu");
        QVERIFY(menu);
        QStringList listed;
        for (QAction *a : menu->actions())
            listed << a->objectName();
        QCOMPARE(listed, QStringList{QStringLiteral("export_via")});
        for (const char *m : {"vial", "dof", "akl", "klc", "cldr", "kbdgen"})
            win->addTarget(QLatin1String(m));
        QVERIFY(settled());
        QVERIFY(menu->isEnabled());
        int exported = 0;
        for (const QVariant &v : cli->exportFormats()) {
            const QVariantMap e = v.toMap();
            const QString format = e.value(QStringLiteral("format")).toString();
            QCOMPARE(action(qPrintable(QStringLiteral("export_") + format)) != nullptr, e.value(QStringLiteral("added")).toBool());
            if (!e.value(QStringLiteral("added")).toBool())
                continue;
            if (e.value(QStringLiteral("folder")).toBool()) { // a kbdgen bundle: made inside the folder picked
                asker->folderAnswer = tmp.filePath(QStringLiteral("bundles"));
                QDir().mkpath(asker->folderAnswer);
                r = run([&] { action(qPrintable(QStringLiteral("export_") + format))->trigger(); });
                asker->folderAnswer.clear();
                QVERIFY2(r.value(1).toBool(), qPrintable(format + QLatin1Char(' ') + r.value(2).toString()));
                QVERIFY2(!QDir(tmp.filePath(QStringLiteral("bundles"))).isEmpty(), qPrintable(format));
                ++exported;
                QVERIFY(settled());
                continue;
            }
            asker->saveAnswer = tmp.filePath(QStringLiteral("export") + e.value(QStringLiteral("suffix")).toString());
            r = run([&] { action(qPrintable(QStringLiteral("export_") + format))->trigger(); });
            QCOMPARE(r.value(0).toString(), QStringLiteral("export"));
            QVERIFY2(r.value(1).toBool(), qPrintable(format + QLatin1Char(' ') + r.value(2).toString()));
            QVERIFY2(QFileInfo(asker->saveAnswer).size() > 0, qPrintable(format));
            QVERIFY(asker->lastFilters.first().contains(e.value(QStringLiteral("suffix")).toString()));
            ++exported;
        }
        QCOMPARE(exported, 7); // VIA, Vial, dof, akl.gg, .klc, CLDR, kbdgen
        QVERIFY(readJson(tmp.filePath(QStringLiteral("export.layout.json"))).contains(QStringLiteral("vendorProductId")));
        QVERIFY(settled());
    }

    // Open reads .kbl.json only: a keymap.json, a .dof, an .xml are refused with a pointer to File › Import.
    void openRefusesOtherFormats()
    {
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        const QByteArray before = doc->bytes();
        for (const char *name : {"tarn-test.dof", "tarn-test.jsonc", "qmk-board.info.json"}) {
            asker->errors.clear();
            QVERIFY(!win->openPath(data(name)));
            QCOMPARE(asker->errors.size(), 1);
            QVERIFY2(asker->errors.first().contains(QStringLiteral("File › Import")), qPrintable(asker->errors.first()));
            QCOMPARE(doc->bytes(), before);
        }
        // A .kbl.json of another format version: yakbd's message, which names 0.12.
        {
            QFile f(data("minimal-qwerty.kbl.json"));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QByteArray old = f.readAll();
            old.replace("\"kbl\": \"0.12\"", "\"kbl\": \"0.8\"").replace("/schema/0.12/", "/schema/0.8/");
            QFile o(tmp.filePath(QStringLiteral("old.kbl.json")));
            QVERIFY(o.open(QIODevice::WriteOnly) && o.write(old) == old.size());
            o.close();
            asker->errors.clear();
            QVERIFY(!win->openPath(o.fileName()));
            QCOMPARE(asker->errors.size(), 1);
            QVERIFY2(asker->errors.first().contains(QStringLiteral("0.12")), qPrintable(asker->errors.first()));
            QCOMPARE(doc->bytes(), before);
        }
        QVERIFY(!Cli::isKblFile(QStringLiteral("/x/keymap.json")) && !Cli::isKblFile(QStringLiteral("a.dof"))
                && Cli::isKblFile(QStringLiteral("a.kbl.json")) && Cli::isKblFile(QStringLiteral("A.KBL.JSON")));
        QStringList filters;
        asker->openAnswers.clear();
        action("openAction")->trigger();
        QCOMPARE(asker->lastFilters, QStringList{QStringLiteral("YAKBD layouts (*.kbl.json *.kbl*.json)")});
        QVERIFY(Cli::isKblFile(QStringLiteral("x.kbl (1).json")) && !Cli::isKblFile(QStringLiteral("x.json")));
    }

    // File › Import › QMK keymap: two questions (the board, the host); the new document adds QMK only.
    void importKeymap()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target");
        const QString keymap = tmp.filePath(QStringLiteral("test.keymap.json"));
        QVERIFY(QFileInfo::exists(keymap));
        QVERIFY(action("import_qmk"));
        asker->openTitles.clear();
        asker->openAnswers = {keymap, data("qmk-board.info.json"), data("minimal-qwerty.kbl.json")};
        QVariantList r = run([&] { action("import_qmk")->trigger(); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("import"));
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(asker->openTitles.size(), 3);
        QCOMPARE(doc->formatVersion(), SchemaModel::latestVersion()); // imports are written in the latest format
        QCOMPARE(doc->addedTargets(), QStringList{QStringLiteral("qmk")});
        QVERIFY(doc->filePath().isEmpty() && doc->dirty());
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/qmk/layout")).toString(), QStringLiteral("LAYOUT_test"));
        QVERIFY(doc->exists(QStringLiteral("/hardware/layers/0/bindings/KeyA")));
        QVERIFY(!settings->recentFiles().contains(keymap)); // Open Recent lists .kbl.json files only
        QVERIFY(settled());
        // Cancelled at the board: nothing runs.
        asker->openAnswers = {keymap};
        QSignalSpy started(cli, &Cli::busyChanged);
        action("import_qmk")->trigger();
        QCOMPARE(started.size(), 0);
    }

    // .dof and akl.gg .jsonc import through convert, each adding its own member only; the finger of a position shows
    // and is edited in the key panel.
    void importDofAklAndFinger()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target");
        win->importFile(QStringLiteral("dof"), data("tarn-test.dof"));
        QVERIFY(QTest::qWaitFor([&] { return doc->loaded() && doc->filePath().isEmpty() && !cli->busy(); }, 30000) && settled());
        QCOMPARE(doc->formatVersion(), SchemaModel::latestVersion());
        QCOMPARE(doc->addedTargets(), QStringList{QStringLiteral("dof")});
        QCOMPARE(doc->valueAt(QStringLiteral("/metadata/name")).toString(), QStringLiteral("Tarn Test"));
        // Its pages: the core ones and .dof; Windows is not added.
        QVERIFY(!win->showPage(QStringLiteral("windows")));
        QVERIFY(win->showPage(QStringLiteral("dof")));
        win->importFile(QStringLiteral("akl"), data("tarn-test.jsonc"));
        QVERIFY(QTest::qWaitFor([&] { return doc->addedTargets() == QStringList{QStringLiteral("akl")} && !cli->busy(); }, 30000) && settled());
        QCOMPARE(doc->valueAt(QStringLiteral("/positions/KeyQ/finger")).toString(), QStringLiteral("LP"));
        win->navigate(QStringLiteral("/hardware/layers/0/bindings/KeyQ"));
        auto *finger = child<QComboBox>("finger");
        QVERIFY(finger && finger->isVisible());
        QCOMPARE(finger->currentData().toString(), QStringLiteral("LP"));
        shot("akl-import-finger");
        const int ri = finger->findData(QStringLiteral("LR"));
        finger->setCurrentIndex(ri);
        emit finger->activated(ri);
        QCOMPARE(doc->valueAt(QStringLiteral("/positions/KeyQ/finger")).toString(), QStringLiteral("LR"));
        doc->undo();
        QCOMPARE(doc->valueAt(QStringLiteral("/positions/KeyQ/finger")).toString(), QStringLiteral("LP"));
        QVERIFY(settled());
    }

    // keyd, new in format 0.13: Layout › Add Build Target… on a 0.12 file adds it and raises the file to 0.13 in one
    // undo step, and the status bar says so; its page shows the members of targets.keyd. With a yakbd that builds
    // keyd: the check lists keyd's kinds, Build writes the .conf, Build Installer the archive, and File › Import reads
    // a keyd .conf and a layout snippet (its dropped parts listed by kind), each adding keyd only.
    void keydTarget()
    {
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.12"));
        const QByteArray before = doc->bytes();
        asker->chooseAnswers = {QStringLiteral("keyd")};
        action("addTargetAction")->trigger();
        const QString said = child<QLabel>("statusText")->text();
        QVERIFY2(said.contains(QStringLiteral("format 0.13")), qPrintable(said));
        bool offered = false;
        for (const Asker::Choice &c : asker->chooseItems)
            offered |= c.key == QLatin1String("keyd") && c.label == QLatin1String("keyd") && c.detail.contains(QStringLiteral("0.13"));
        QVERIFY(offered);
        if (!qEnvironmentVariable("YAKBD_SHOTS").isEmpty()) {
            // The dialog itself (DialogAsker), with the items the window offered and keyd picked.
            DialogAsker real;
            real.choose(win, asker->chooseTitle, asker->chooseText, asker->chooseItems, QStringLiteral("Add"), [](const QString &) {});
            auto *dialog = win->findChild<QDialog *>(QStringLiteral("chooseDialog"));
            QVERIFY(dialog && QTest::qWaitForWindowExposed(dialog));
            auto *list = dialog->findChild<QListWidget *>(QStringLiteral("chooseList"));
            for (int i = 0; i < list->count(); ++i)
                if (list->item(i)->data(Qt::UserRole).toString() == QLatin1String("keyd"))
                    list->setCurrentRow(i);
            QTest::qWait(200);
            dialog->grab().save(QDir(qEnvironmentVariable("YAKBD_SHOTS")).filePath(QStringLiteral("add-build-target-keyd.png")));
            dialog->reject();
        }
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.13"));
        QCOMPARE(doc->valueAt(QStringLiteral("/$schema")).toString(), SchemaModel::schemaIdOf(QStringLiteral("0.13")));
        QCOMPARE(doc->addedTargets(), (QStringList{QStringLiteral("windows"), QStringLiteral("keyd")}));
        QCOMPARE(win->currentPageKey(), QStringLiteral("keyd"));
        QCOMPARE(schema->version(), QStringLiteral("0.13"));
        // The page's fields are the schema's members of targets.keyd.
        for (const char *f : {"/targets/keyd/ids", "/targets/keyd/name", "/targets/keyd/keys", "/targets/keyd/capsLock",
                              "/targets/keyd/deadKeys"})
            QVERIFY2(win->findChild<QWidget *>(QLatin1String(f)), f);
        bool onLoss = false; // a group of its own: its fields are below it
        for (QWidget *w : win->findChildren<QWidget *>())
            onLoss |= w->objectName().startsWith(QLatin1String("/targets/keyd/onLoss/"));
        QVERIFY(onLoss);
        // A field set on the page lands in the file; Undo takes it back.
        auto *name = child<QLineEdit>("/targets/keyd/name");
        QVERIFY(name && name->isVisible());
        name->setText(QStringLiteral("demo"));
        emit name->editingFinished();
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/keyd/name")).toString(), QStringLiteral("demo"));
        doc->undo();
        QVERIFY(!doc->exists(QStringLiteral("/targets/keyd/name")));
        if (!cli->hasTarget(QStringLiteral("keyd"))) {
            doc->undo();
            QCOMPARE(doc->bytes(), before);
            QVERIFY(settled());
            QSKIP("yakbd has no keyd target");
        }
        // The check after adding is for keyd: the Problems panel lists its kinds (the defaults it takes).
        QVERIFY(settled());
        QCOMPARE(cli->target(), QStringLiteral("keyd"));
        QStringList kinds;
        for (const ReportEntry &e : report->entries())
            if (e.kind.startsWith(QLatin1String("keyd")))
                kinds << e.kind;
        QVERIFY2(kinds.contains(QStringLiteral("keydDefault.ids")), qPrintable(kinds.join(QLatin1Char(' '))));
        shot("keyd-page");

        // Build: the .conf (and the compose lines); Build Installer: the archive.
        const QVariantMap info = cli->targetInfo();
        QString conf;
        QVariantList r;
        if (info.value(QStringLiteral("compileOutput")).toString() == QLatin1String("file")) {
            asker->saveAnswer = tmp.filePath(QStringLiteral("keyd-build") + info.value(QStringLiteral("compileSuffix")).toString());
            r = run([&] { action("compileAction")->trigger(); });
            conf = asker->saveAnswer;
        } else {
            asker->folderAnswer = tmp.filePath(QStringLiteral("keyd-build"));
            QDir().mkpath(asker->folderAnswer);
            r = run([&] { action("compileAction")->trigger(); });
            QDirIterator it(asker->folderAnswer, {QStringLiteral("*.conf")}, QDir::Files, QDirIterator::Subdirectories);
            if (it.hasNext())
                conf = it.next();
            asker->folderAnswer.clear();
        }
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY2(conf.endsWith(QStringLiteral(".conf")), qPrintable(conf));
        QFile cf(conf);
        QVERIFY(cf.open(QIODevice::ReadOnly));
        const QByteArray confBytes = cf.readAll();
        QVERIFY2(confBytes.contains("[ids]") && confBytes.contains(":layout]"), confBytes.constData());
        QVERIFY(settled());
        QCOMPARE(info.value(QStringLiteral("installerSuffix")).toString(), QStringLiteral(".tar.gz"));
        asker->saveAnswer = tmp.filePath(QStringLiteral("keyd-layout.tar.gz"));
        r = run([&] { action("installerAction")->trigger(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(asker->lastSuggested.endsWith(QStringLiteral(".tar.gz")));
        QVERIFY(QFileInfo(asker->saveAnswer).size() > 100);
        QVERIFY(settled());

        // File › Import › keyd Configuration: the .conf just built, then a layout snippet without [ids].
        QVERIFY(action("import_keyd"));
        asker->openAnswers = {conf};
        asker->lastFilters.clear();
        r = run([&] { action("import_keyd")->trigger(); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("import"));
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY2(asker->lastFilters.first().contains(QStringLiteral(".conf")), qPrintable(asker->lastFilters.join(QLatin1Char(';'))));
        QVERIFY(asker->lastFilters.last().contains(QStringLiteral("(*)"))); // snippets have no suffix
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.13"));
        QCOMPARE(doc->addedTargets(), QStringList{QStringLiteral("keyd")});
        QVERIFY(doc->filePath().isEmpty() && doc->dirty());
        QCOMPARE(doc->valueAt(QStringLiteral("/hardware/layers/0/bindings/KeyQ")).toString(), QStringLiteral("q"));
        QVERIFY(settled());
        win->importFile(QStringLiteral("keyd"), data("keyd-snippet"));
        QVERIFY(QTest::qWaitFor([&] { return doc->valueAt(QStringLiteral("/hardware/layers/0/bindings/KeyQ")).toString() == QStringLiteral("ä") && !cli->busy(); }, 30000));
        QVERIFY(settled());
        QCOMPARE(doc->addedTargets(), QStringList{QStringLiteral("keyd")});
        bool dropped = false;
        for (const ReportEntry &e : report->entries())
            dropped |= e.kind == QLatin1String("keyd.sectionDropped");
        QVERIFY(dropped); // [nav] is not part of the layout: listed, not kept
        QVERIFY(win->showPage(QStringLiteral("keyd")));
        shot("keyd-import");
    }

    void cleanupTestCase()
    {
        settled();
        delete win;
    }
};

QTEST_MAIN(TestFormats)
#include "tst_formats.moc"
