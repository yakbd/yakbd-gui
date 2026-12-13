// Format 0.8 in the window: the QMK and Kanata page and its fills (board from an info.json, host table from a layout
// file, through yakbd pin), builds for the qmk and kanata targets, File › Export (VIA, Vial, dof, akl.gg), opening a
// QMK keymap.json (board and host asked), a .dof and an akl.gg .jsonc, and the key panel's finger. The CLI cases run
// the real yakbd and skip when it has no qmk target (before yakbd 0.11.0); dialogs answer from a queue.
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
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QStyle>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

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
    void folder(QWidget *, const QString &, const QString &, PathDone done) override { done({}); }
    void error(QWidget *, const QString &) override {}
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

    // The bundled 0.8 schema has the new members; the page and the problems' pointers lead to them.
    void pageAndSchema()
    {
        QVERIFY(SchemaModel::versions().contains(QStringLiteral("0.8")));
        QCOMPARE(SchemaModel::schemaIdOf(QStringLiteral("0.8")), QStringLiteral("https://yakbd.github.io/kbl-spec/schema/0.8/kbl.schema.json"));
        QCOMPARE(MainWindow::pageKeyFor({QStringLiteral("targets"), QStringLiteral("qmk")}, false), QStringLiteral("qmkKanata"));
        QCOMPARE(MainWindow::pageKeyFor({QStringLiteral("targets"), QStringLiteral("hostLayout")}, false), QStringLiteral("qmkKanata"));
        QCOMPARE(MainWindow::pageKeyFor({QStringLiteral("targets"), QStringLiteral("kanata")}, false), QStringLiteral("qmkKanata"));
        QCOMPARE(MainWindow::pageKeyFor({QStringLiteral("targets"), QStringLiteral("dof")}, false), QStringLiteral("targets"));
        QVERIFY(Cli::needsImport(QStringLiteral("/x/keymap.json")) && Cli::needsImport(QStringLiteral("/x/mine.keymap.json"))
                && Cli::needsImport(QStringLiteral("a.dof")) && Cli::needsImport(QStringLiteral("a.jsonc"))
                && !Cli::needsImport(QStringLiteral("a.kbl.json")) && !Cli::needsImport(QStringLiteral("info.json")));
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        win->navigate(QStringLiteral("/targets/qmk/keys"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("qmkKanata"));
        auto *section = child<BoardSection>("boardSection");
        QVERIFY(section && section->isVisible());
        QCOMPARE(section->boardText(), QStringLiteral("not set"));
        QCOMPARE(section->hostText(), QStringLiteral("not set"));
        // Without a qmk target in the CLI the fills are off and say why.
        QCOMPARE(child<QPushButton>("boardFill")->isEnabled(), qmkCli());
    }

    // A board of several layout macros needs one named in the section (the file before 0.8 has no layout field): the
    // tool's message names them and nothing changes; named, with a keyboard name, the fill takes both.
    void fillNeedsTheLayoutMacro()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target (before 0.11.0)");
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        win->navigate(QStringLiteral("/targets/qmk/keys"));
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
        // The qmk fields the raise to 0.8 brought come next in Tab order, before the Problems panel.
        auto *hostFill = child<QPushButton>("hostFill");
        hostFill->setFocus();
        QVERIFY(QTest::qWaitFor([&] { return hostFill->hasFocus(); }, 2000) || !qApp->focusWidget());
        QWidget *next = hostFill->nextInFocusChain();
        while (next && !(next->focusPolicy() & Qt::TabFocus))
            next = next->nextInFocusChain();
        QVERIFY(next);
        QVERIFY2(next->objectName().startsWith(QStringLiteral("/targets/")), qPrintable(next->objectName()));
    }

    // Board and host table filled through yakbd pin: only the filled members come back, as one undo step that also
    // raises the 0.4 file to 0.8; undo takes all of it away.
    void fillBoardAndHost()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target (before 0.11.0)");
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        win->navigate(QStringLiteral("/targets/qmk/keys"));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.4"));
        asker->openAnswers = {data("qmk-board.info.json")};
        QVariantList r = run([&] { child<QPushButton>("boardFill")->click(); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("fill"));
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.8"));
        QCOMPARE(doc->valueAt(QStringLiteral("/$schema")).toString(), SchemaModel::schemaIdOf(QStringLiteral("0.8")));
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/qmk/layout")).toString(), QStringLiteral("LAYOUT_test"));
        QCOMPARE(doc->countAt(QStringLiteral("/targets/qmk/keys")), 10);
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/qmk/via/vendorId")).toString(), QStringLiteral("0xFEED"));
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
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.4"));
        QVERIFY(!doc->exists(QStringLiteral("/targets/qmk")));
        QVERIFY(!doc->exists(QStringLiteral("/positions/ShiftLeft")));
        doc->redo();
        QCOMPARE(doc->countAt(QStringLiteral("/targets/qmk/keys")), 10);
        QVERIFY(settled());

        // The host table from a layout file (here a .kbl.json: its layers).
        asker->openAnswers = {data("minimal-qwerty.kbl.json")};
        r = run([&] { child<QPushButton>("hostFill")->click(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(doc->countAt(QStringLiteral("/targets/hostLayout/characters")) > 20);
        QVERIFY(child<BoardSection>("boardSection")->hostText().contains(QStringLiteral("character")));
        QVERIFY(!doc->exists(QStringLiteral("/targets/kanata")));
        QVERIFY(settled());
        win->navigate(QStringLiteral("/targets/qmk/keys"));
        shot("qmk-kanata-filled");

        // The forms follow the file: 0.8 shows targets.qmk's fields; the keyboard name lifts qmk.boardMissing.
        action("target_qmk")->trigger();
        QVERIFY(settled());
        bool boardMissing = false;
        for (const ReportEntry &e : report->entries())
            boardMissing |= e.kind == QLatin1String("qmk.boardMissing");
        QVERIFY(boardMissing);
        shot("problems-qmk-kinds");
        auto *keyboard = win->findChild<QLineEdit *>(QStringLiteral("/targets/qmk/keyboard"));
        if (!keyboard)
            for (QLineEdit *e : win->findChildren<QLineEdit *>())
                if (e->objectName().contains(QLatin1String("/targets/qmk/keyboard")))
                    keyboard = e;
        QVERIFY(keyboard);
        doc->setValueAt(QStringLiteral("/targets/qmk/keyboard"), QStringLiteral("test/board"), QStringLiteral("Set keyboard"));
        QVERIFY(settled());
        r = run([&] { cli->validate(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
    }

    // keymap.json and .kbd through Layout › Build; VIA, Vial, dof and akl.gg through File › Export.
    void buildAndExport()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target (before 0.11.0)");
        QVERIFY(doc->exists(QStringLiteral("/targets/qmk/keyboard")));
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
        QVERIFY(menu && menu->isEnabled());
        for (const QVariant &v : Cli::exportFormats()) {
            const QVariantMap e = v.toMap();
            const QString format = e.value(QStringLiteral("format")).toString();
            asker->saveAnswer = tmp.filePath(QStringLiteral("export") + e.value(QStringLiteral("suffix")).toString());
            r = run([&] { action(qPrintable(QStringLiteral("export_") + format))->trigger(); });
            QCOMPARE(r.value(0).toString(), QStringLiteral("export"));
            QVERIFY2(r.value(1).toBool(), qPrintable(format + QLatin1Char(' ') + r.value(2).toString()));
            QVERIFY2(QFileInfo(asker->saveAnswer).size() > 0, qPrintable(format));
            QVERIFY(asker->lastFilters.first().contains(e.value(QStringLiteral("suffix")).toString()));
        }
        QVERIFY(readJson(tmp.filePath(QStringLiteral("export.layout.json"))).contains(QStringLiteral("vendorProductId")));
        QVERIFY(settled());
    }

    // A keymap.json opens after two questions (the board, the host); the converted file holds its bindings.
    void openKeymap()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target (before 0.11.0)");
        const QString keymap = tmp.filePath(QStringLiteral("test.keymap.json"));
        QVERIFY(QFileInfo::exists(keymap));
        asker->openTitles.clear();
        asker->openAnswers = {data("qmk-board.info.json"), data("minimal-qwerty.kbl.json")};
        QVariantList r = run([&] { win->openPath(keymap); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("import"));
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(asker->openTitles.size(), 2);
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.8"));
        QCOMPARE(doc->valueAt(QStringLiteral("/targets/qmk/layout")).toString(), QStringLiteral("LAYOUT_test"));
        QVERIFY(doc->exists(QStringLiteral("/hardware/layers/0/bindings/KeyA")));
        QVERIFY(settled());
        // Cancelled at the board: nothing runs.
        asker->openAnswers.clear();
        QSignalSpy started(cli, &Cli::busyChanged);
        QVERIFY(win->openPath(keymap));
        QCOMPARE(started.size(), 0);
    }

    // .dof and akl.gg .jsonc open through convert; the finger of a position shows and is edited in the key panel.
    void openDofAklAndFinger()
    {
        if (!qmkCli())
            QSKIP("yakbd has no qmk target (before 0.11.0)");
        QVERIFY(openSettled(data("tarn-test.dof")));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.8"));
        QCOMPARE(doc->valueAt(QStringLiteral("/metadata/name")).toString(), QStringLiteral("Tarn Test"));
        QVERIFY(openSettled(data("tarn-test.jsonc")));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.8"));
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

    // A file before 0.8 has no finger member: the field is not offered.
    void noFingerBefore08()
    {
        QVERIFY(win->openPath(data("minimal-qwerty.kbl.json")));
        QVERIFY(settled());
        win->navigate(QStringLiteral("/hardware/layers/0/bindings/KeyQ"));
        auto *finger = child<QComboBox>("finger");
        QVERIFY(finger);
        QVERIFY(!finger->isVisible());
    }

    void cleanupTestCase()
    {
        settled();
        delete win;
    }
};

QTEST_MAIN(TestFormats)
#include "tst_formats.moc"
