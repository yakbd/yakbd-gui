// The editor with the released yakbd CLI: open, edit, save, reopen, validate; import, pin, build.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGuiApplication>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

using namespace kbl;

static QString data(const char *name)
{
    return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
}

class TestCli : public QObject
{
    Q_OBJECT

    QString program;

    // Runs one Cli operation to the end; returns the finished() arguments.
    QList<QVariant> run(Cli &cli, const std::function<bool()> &start)
    {
        QSignalSpy spy(&cli, &Cli::finished);
        if (!start())
            return {};
        if (!spy.wait(60000))
            return {};
        return spy.takeFirst();
    }

private slots:
    void initTestCase()
    {
        AppSettings::setPersistent(false);
        program = qEnvironmentVariable("YAKBD_CLI");
        if (program.isEmpty() || !QFileInfo(program).isExecutable())
        {
            if (qEnvironmentVariableIsSet("YAKBD_REQUIRE_CLI"))
                QFAIL("no yakbd CLI, and YAKBD_REQUIRE_CLI is set");
            QSKIP("no yakbd CLI (set YAKBD_CLI or configure with network access)");
        }
    }

    void locate()
    {
        KblDocument doc;
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        QVERIFY2(cli.available(), qPrintable(cli.problem()));
        QVERIFY(cli.version().startsWith(QLatin1String("0.")));
    }

    // The discriminating test: open a layout, edit a key, save, reopen, and the released CLI validates it.
    void editSaveReopenValidate()
    {
        QTemporaryDir tmp;
        const QString out = tmp.filePath(QStringLiteral("edited.kbl.json"));
        {
            KblDocument doc;
            QVERIFY(doc.open(data("latin-altgr-deadkeys.kbl.json")));
            doc.setBinding(0, QStringLiteral("KeyQ"), QStringLiteral("text"), QStringLiteral("æ"));
            doc.setBinding(1, QStringLiteral("KeyQ"), QStringLiteral("text"), QStringLiteral("Æ"));
            doc.setBinding(4, QStringLiteral("KeyW"), QStringLiteral("deadKey"), QStringLiteral("grave"));
            QVERIFY(doc.dirty());
            QVERIFY(doc.saveAs(out));
            QVERIFY(!doc.dirty());
        }
        KblDocument again;
        QVERIFY(again.open(out));
        QCOMPARE(again.bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString(), QStringLiteral("æ"));
        QCOMPARE(again.bindingAt(4, QStringLiteral("KeyW")).value(QStringLiteral("kind")).toString(), QStringLiteral("deadKey"));

        // yakbd validate, run directly
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(program, {QStringLiteral("validate"), QStringLiteral("-target"), QStringLiteral("windows"), out});
        QVERIFY(p.waitForFinished(60000));
        QVERIFY2(p.exitCode() == 0, p.readAll().constData());

        // and through the editor's Cli, which fills the report
        ReportModel report;
        Cli cli(&again, &report, nullptr);
        cli.locate();
        const QList<QVariant> r = run(cli, [&] { return cli.validate(); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("validate"));
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(report.errorCount(), 0);
        QVERIFY(report.defaultCount() > 0);
    }

    void problemsPointIntoTheDocument()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        QVERIFY(doc.setJsonAt(QStringLiteral("/hardware/layers/0/id"), QStringLiteral("5")).isEmpty());
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        const QList<QVariant> r = run(cli, [&] { return cli.validate(); });
        QVERIFY(!r.value(1).toBool());
        QVERIFY(report.errorCount() >= 1);
        bool found = false;
        for (const ReportEntry &e : report.entries())
            if (e.pointer == QLatin1String("/hardware/layers/0/id"))
                found = true;
        QVERIFY(found);
    }

    void importKlc()
    {
        QTemporaryDir tmp;
        const QString klc = tmp.filePath(QStringLiteral("sample.klc"));
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(program, {QStringLiteral("convert"), QStringLiteral("-q"), data("minimal-qwerty.kbl.json"), klc});
        QVERIFY(p.waitForFinished(60000));
        QVERIFY2(p.exitCode() == 0, p.readAll().constData());

        KblDocument doc;
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        QVERIFY(Cli::needsImport(klc));
        const QList<QVariant> r = run(cli, [&] { return cli.importLayout(klc); });
        QCOMPARE(r.value(0).toString(), QStringLiteral("import"));
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(doc.loaded());
        QVERIFY(doc.dirty());
        QVERIFY(doc.filePath().isEmpty());
        QCOMPARE(doc.bindingAt(0, QStringLiteral("KeyQ")).value(QStringLiteral("value")).toString(), QStringLiteral("q"));
        QCOMPARE(report.source(), QStringLiteral("import"));
        for (const ReportEntry &e : report.entries())
            QVERIFY(e.pointer.isEmpty()); // import locations are in the .klc file
    }

    // CLDR keyboard XML and a layout DLL open through convert as well (both made here by the CLI).
    void importCldrAndDll()
    {
        QTemporaryDir tmp;
        const QString xml = tmp.filePath(QStringLiteral("pt-abnt2.xml"));
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(program, {QStringLiteral("convert"), QStringLiteral("-q"), data("cldr-pt-abnt2.kbl.json"), xml});
        QVERIFY(p.waitForFinished(60000));
        QVERIFY2(p.exitCode() == 0, p.readAll().constData());
        p.start(program, {QStringLiteral("compile"), QStringLiteral("-q"), QStringLiteral("-target"), QStringLiteral("x64"),
                          QStringLiteral("-o"), tmp.filePath(QStringLiteral("dll")), data("minimal-qwerty.kbl.json")});
        QVERIFY(p.waitForFinished(60000));
        QVERIFY2(p.exitCode() == 0, p.readAll().constData());
        QDirIterator it(tmp.filePath(QStringLiteral("dll")), {QStringLiteral("*.dll")}, QDir::Files, QDirIterator::Subdirectories);
        QVERIFY(it.hasNext());
        const QString dll = it.next();

        for (const QString &source : {xml, dll}) {
            KblDocument doc;
            ReportModel report;
            Cli cli(&doc, &report, nullptr);
            cli.locate();
            QVERIFY(Cli::needsImport(source));
            const QList<QVariant> r = run(cli, [&] { return cli.importLayout(source); });
            QVERIFY2(r.value(1).toBool(), qPrintable(source + QStringLiteral(": ") + r.value(2).toString()));
            QVERIFY(doc.loaded());
            QVERIFY(doc.dirty());
            QVERIFY(!doc.layers().isEmpty());
            QVERIFY(!doc.bindingAt(0, QStringLiteral("KeyA")).value(QStringLiteral("value")).toString().isEmpty());
        }
    }

    void pinBuildInstaller()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        QList<QVariant> r = run(cli, [&] { return cli.pinDefaults(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(doc.exists(QStringLiteral("/targets/windows/dllName")));
        QCOMPARE(doc.undoText(), QStringLiteral("Pin defaults"));
        // Every default choice is in the file now: validate with -strict-defaults (defaults are errors) passes.
        {
            QTemporaryDir t;
            const QString pinned = t.filePath(QStringLiteral("pinned.kbl.json"));
            QVERIFY(doc.saveAs(pinned));
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(program, {QStringLiteral("validate"), QStringLiteral("-target"), QStringLiteral("windows"), QStringLiteral("-strict-defaults"), pinned});
            QVERIFY(p.waitForFinished(60000));
            QVERIFY2(p.exitCode() == 0, p.readAll().constData());
        }

        QTemporaryDir tmp;
        r = run(cli, [&] { return cli.compile(tmp.filePath(QStringLiteral("dlls"))); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QStringList dlls;
        QDirIterator it(tmp.filePath(QStringLiteral("dlls")), {QStringLiteral("*.dll")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            dlls << it.next();
        QVERIFY2(dlls.size() >= 3, qPrintable(dlls.join(QLatin1Char(' '))));

        const QString setup = tmp.filePath(QStringLiteral("layout-setup.exe"));
        r = run(cli, [&] { return cli.buildInstaller(setup); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(QFileInfo(setup).size() > 10000);
    }

    // The target picker: a CLI with targets lists them; validate, pin, compile and installer run for the picked one.
    // Windows gets -target windows like every other target.
    void targets()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
        const QByteArray original = doc.bytes();
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        QStringList names;
        for (const QVariant &t : cli.targets())
            names << t.toMap().value(QStringLiteral("name")).toString();
        QCOMPARE(names.value(0), QStringLiteral("windows"));
        QVERIFY(names.contains(QLatin1String("macos")));
        QVERIFY(names.contains(QLatin1String("xkb")));
        cli.setTarget(QStringLiteral("nosuch"));
        QCOMPARE(cli.target(), QStringLiteral("windows")); // an unknown pick falls back to Windows
        QList<QVariant> r = run(cli, [&] { return cli.validate(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(cli.log().contains(QLatin1String("validate -target windows")));
        cli.setTarget(QStringLiteral("macos"));
        QCOMPARE(cli.target(), QStringLiteral("macos"));
        QCOMPARE(cli.targetInfo().value(QStringLiteral("installerSuffix")).toString(), QStringLiteral(".zip"));
        QCOMPARE(cli.targetLabel(QStringLiteral("macos")), QStringLiteral("macOS"));
        for (const QVariant &t : cli.targets()) // the XKB target hands out a .tar.gz archive
            if (t.toMap().value(QStringLiteral("name")) == QLatin1String("xkb"))
                QCOMPARE(t.toMap().value(QStringLiteral("installerSuffix")).toString(), QStringLiteral(".tar.gz"));

        r = run(cli, [&] { return cli.validate(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QCOMPARE(cli.reportTarget(), QStringLiteral("macos"));
        QVERIFY(cli.log().contains(QLatin1String("validate -target macos")));
        bool macosDefault = false;
        for (const ReportEntry &e : report.entries())
            macosDefault = macosDefault || e.kind.startsWith(QLatin1String("macosDefault."));
        QVERIFY(macosDefault);

        QTemporaryDir tmp;
        r = run(cli, [&] { return cli.compile(tmp.filePath(QStringLiteral("out"))); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QStringList bundles = QDir(tmp.filePath(QStringLiteral("out"))).entryList({QStringLiteral("*.bundle")}, QDir::Dirs);
        QCOMPARE(bundles.size(), 1);
        const QString zip = tmp.filePath(QStringLiteral("layout.zip"));
        r = run(cli, [&] { return cli.buildInstaller(zip); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(QFileInfo(zip).size() > 100);

        // Pin writes targets.macos in one undo step; the format version stays.
        r = run(cli, [&] { return cli.pinDefaults(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(doc.exists(QStringLiteral("/targets/macos")));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.4"));
        QCOMPARE(doc.undoText(), QStringLiteral("Pin macOS defaults"));
        doc.undo();
        QCOMPARE(doc.bytes(), original);

        // The same for Linux (XKB).
        cli.setTarget(QStringLiteral("xkb"));
        r = run(cli, [&] { return cli.pinDefaults(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(doc.exists(QStringLiteral("/targets/xkb")));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.4"));
        QCOMPARE(doc.undoText(), QStringLiteral("Pin Linux (XKB) defaults"));
        doc.undo();
        QCOMPARE(doc.bytes(), original);
    }

    // The targets come from one `yakbd targets -json`, Windows first.
    void targetList()
    {
        KblDocument doc;
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        const QVariantList list = cli.listedTargets();
        QVERIFY(!list.isEmpty());
        QCOMPARE(cli.targets().mid(1), list);
        bool keyman = false;
        for (const QVariant &t : list)
            if (t.toMap().value(QStringLiteral("name")) == QLatin1String("keyman")) {
                keyman = true;
                QVERIFY(t.toMap().value(QStringLiteral("pin")).toBool());
                QCOMPARE(t.toMap().value(QStringLiteral("installerSuffix")).toString(), QStringLiteral(".kmp"));
            }
        QVERIFY(keyman);
    }

    // A 0.5 file (the taskbar icon) checks clean and builds its Windows installer, with a yakbd that reads 0.5.
    void formatVersion05()
    {
        QProcess p;
        p.start(program, {QStringLiteral("icon"), QStringLiteral("-h")});
        p.waitForFinished(10000);
        if (!(p.readAllStandardOutput() + p.readAllStandardError()).contains("indicatorIcon"))
            QSKIP("this yakbd reads no format 0.5 (yakbd 0.8.0 and later)");
        KblDocument doc;
        QVERIFY(doc.open(data("indicator-icon.kbl.json")));
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.5"));
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        QList<QVariant> r = run(cli, [&] { return cli.validate(); });
        QVERIFY(r.value(1).toBool());
        QCOMPARE(report.errorCount(), 0);
        QTemporaryDir tmp;
        r = run(cli, [&] { return cli.buildInstaller(tmp.filePath(QStringLiteral("setup.exe"))); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(QFileInfo(tmp.filePath(QStringLiteral("setup.exe"))).size() > 0);
    }

    // A file of a format version before 0.4 opens and saves as it is; the CLI's error, at /kbl, says the two strings
    // that make it a 0.4 file, and Problems links it.
    void olderFormatVersion()
    {
        QFile f(data("minimal-qwerty.kbl.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray bytes = f.readAll();
        bytes.replace("\"kbl\": \"0.4\"", "\"kbl\": \"0.3\"").replace("/schema/0.4/", "/schema/0.3/");
        KblDocument doc;
        QVERIFY(doc.loadBytes(bytes, QStringLiteral("old.kbl.json"), true));
        QCOMPARE(doc.bytes(), bytes);
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        const QList<QVariant> r = run(cli, [&] { return cli.validate(); });
        QVERIFY(!r.value(1).toBool());
        bool found = false;
        for (const ReportEntry &e : report.entries())
            if (e.pointer == QLatin1String("/kbl") && e.severity == QLatin1String("error")) {
                found = true;
                QVERIFY2(e.message.contains(QLatin1String("format version \"0.3\" is not read by this yakbd (it reads 0.4")), qPrintable(e.message));
                QVERIFY2(e.message.contains(QLatin1String("https://yakbd.github.io/kbl-spec/schema/0.4/kbl.schema.json")), qPrintable(e.message));
            }
        QVERIFY(found);
        QCOMPARE(doc.formatVersion(), QStringLiteral("0.3"));
    }

    // The Android, iOS, ChromeOS and Keyman targets: what each build writes (a file or a folder) and whether it has
    // an installer come from the tool itself; each builds the touch example. Derive from Hardware adds only the touch
    // layout.
    void touchTargets()
    {
        KblDocument doc;
        QVERIFY(doc.open(data("touch-onscreen-targets.kbl.json")));
        ReportModel report;
        Cli cli(&doc, &report, nullptr);
        cli.locate();
        QVariantMap info;
        for (const QVariant &t : cli.targets())
            info[t.toMap().value(QStringLiteral("name")).toString()] = t;
        for (const char *t : {"android", "androidime", "ios", "chromeos", "keyman"})
            if (!info.contains(QLatin1String(t)))
                QFAIL(qPrintable(QStringLiteral("this yakbd has no %1 target").arg(QLatin1String(t))));
        auto at = [&](const char *t, const char *k) { return info.value(QLatin1String(t)).toMap().value(QLatin1String(k)); };
        QCOMPARE(at("chromeos", "compileOutput").toString(), QStringLiteral("folder"));
        QCOMPARE(at("chromeos", "installerSuffix").toString(), QStringLiteral(".zip"));
        QCOMPARE(cli.deriveTarget(), QStringLiteral("androidime"));

        QTemporaryDir tmp;
        QList<QVariant> r;
        for (const char *t : {"android", "androidime", "ios", "chromeos", "keyman"}) {
            cli.setTarget(QLatin1String(t));
            r = run(cli, [&] { return cli.validate(); });
            QVERIFY2(r.value(1).toBool(), qPrintable(QLatin1String(t) + QStringLiteral(": ") + r.value(2).toString()));
            QCOMPARE(cli.reportTarget(), QLatin1String(t));
        }
        // Each build goes where the tool says it writes (one file or a folder); a folder that is the build itself is
        // made inside the picked one, so nothing there is overwritten.
        for (const char *t : {"android", "androidime", "ios"}) {
            cli.setTarget(QLatin1String(t));
            const QVariantMap ti = cli.targetInfo();
            const bool file = ti.value(QStringLiteral("compileOutput")).toString() == QLatin1String("file");
            const QString out = tmp.filePath(QLatin1String(t) + (file ? ti.value(QStringLiteral("compileSuffix")).toString() : QString()));
            r = run(cli, [&] { return cli.compile(out); });
            QVERIFY2(r.value(1).toBool(), qPrintable(QLatin1String(t) + QStringLiteral(": ") + r.value(2).toString()));
            if (file)
                QVERIFY(QFileInfo(out).size() > 0);
            else if (ti.value(QStringLiteral("compileOwnFolder")).toBool())
                QVERIFY(!QDir(out + QStringLiteral("/touch-onscreen-targets-") + QLatin1String(t)).isEmpty());
            else
                QVERIFY(!QDir(out).isEmpty());
        }
        // ChromeOS: the extension folder and its zip.
        cli.setTarget(QStringLiteral("chromeos"));
        r = run(cli, [&] { return cli.compile(tmp.filePath(QStringLiteral("cros"))); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        r = run(cli, [&] { return cli.buildInstaller(tmp.filePath(QStringLiteral("cros.zip"))); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(QFileInfo(tmp.filePath(QStringLiteral("cros.zip"))).size() > 100);
        // Keyman: the package folder (its sources, and the package when kmc is on the PATH).
        cli.setTarget(QStringLiteral("keyman"));
        r = run(cli, [&] { return cli.compile(tmp.filePath(QStringLiteral("keyman"))); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(!QDir(tmp.filePath(QStringLiteral("keyman"))).isEmpty());
        // Without kmc the package is not built, and the message says why (the tool's reason, not "0 error(s)").
        if (QStandardPaths::findExecutable(QStringLiteral("kmc")).isEmpty()) {
            r = run(cli, [&] { return cli.buildInstaller(tmp.filePath(QStringLiteral("keyman.kmp"))); });
            QVERIFY(!r.value(1).toBool());
            QVERIFY2(r.value(2).toString().contains(QLatin1String("kmc")), qPrintable(r.value(2).toString()));
        }

        // Edits the Touch Layout page makes, as it makes them, leave a layout the tool accepts.
        doc.setValueAt(QStringLiteral("/touch/0/minDeviceWidth"), 40, QStringLiteral("Minimum width"));
        doc.setValueAt(QStringLiteral("/touch/0/orientation"), QStringLiteral("portrait"), QStringLiteral("Orientation"));
        doc.insertTouchRow(0, 0, 3);
        doc.placeTouchKey(0, 0, 3, 0, QStringLiteral("space"));
        doc.insertTouchKey(0, 0, 3, 1, QStringLiteral("period"));
        doc.setTouchKeyValue(QStringLiteral("period"), QStringLiteral("output"), QStringLiteral("."));
        doc.setTouchRowHeight(0, 0, 3, 1.25);
        doc.setTouchKeyValue(QStringLiteral("q"), QStringLiteral("hint"), QStringLiteral("1"));
        doc.setTouchKeyValue(QStringLiteral("q"), QStringLiteral("width"), 1.0);
        doc.setTouchKeyList(QStringLiteral("q"), QStringLiteral("longPressKeyIds"), {QStringLiteral("1"), QStringLiteral("ü")});
        doc.setTouchKeyValue(QStringLiteral("q"), QStringLiteral("longPressDefaultKeyId"), QStringLiteral("1"));
        doc.setTouchKeyList(QStringLiteral("e"), QStringLiteral("multiTapKeyIds"), {QStringLiteral("aeLig")});
        doc.setFlickSegments(QStringLiteral("e"), {QVariantMap{{QStringLiteral("directions"), QStringLiteral("ne s")}, {QStringLiteral("keyId"), QStringLiteral("3")}}});
        QVERIFY(doc.addTouchLayer(0, QStringLiteral("emoji")).isEmpty());
        doc.insertTouchKey(0, 0, 3, 2, QStringLiteral("toEmoji")); // a new key, defined by its first value
        doc.setTouchKeyValue(QStringLiteral("toEmoji"), QStringLiteral("layerId"), QStringLiteral("emoji"));
        doc.setValueAt(QStringLiteral("/touch/0/layers/4/returnLayerId"), QStringLiteral("base"));
        for (const char *t : {"androidime", "ios"}) {
            cli.setTarget(QLatin1String(t));
            r = run(cli, [&] { return cli.validate(); });
            QVERIFY2(r.value(1).toBool() && report.errorCount() == 0, qPrintable(QLatin1String(t) + QStringLiteral(" after touch edits: ") + r.value(2).toString() + cli.log().right(1500)));
        }
        QVERIFY(doc.saveAs(tmp.filePath(QStringLiteral("edited.kbl.json"))));

        // Derive from Hardware: only touch and the keys it uses, one undo step; the format version stays.
        KblDocument hw;
        QVERIFY(hw.open(data("minimal-qwerty.kbl.json")));
        const QByteArray before = hw.bytes();
        Cli hcli(&hw, &report, nullptr);
        hcli.locate();
        r = run(hcli, [&] { return hcli.deriveTouch(); });
        QVERIFY2(r.value(1).toBool(), qPrintable(r.value(2).toString()));
        QVERIFY(hw.exists(QStringLiteral("/touch/0/layers/0/rows")));
        QVERIFY(!hw.exists(QStringLiteral("/targets/androidime")));
        QVERIFY(!hw.exists(QStringLiteral("/targets/android")));
        QCOMPARE(hw.undoText(), QStringLiteral("Derive touch layout"));
        QCOMPARE(hw.formatVersion(), QStringLiteral("0.4"));
        QVERIFY(hw.touchLayout(0, 0).value(QStringLiteral("rows")).toList().size() >= 3);
        hw.undo();
        QCOMPARE(hw.bytes(), before);
    }

    // Every object with required members that a form can create (the form pages' objects and their nested objects):
    // setting any one of its fields alone on a file without the object gives an object the CLI accepts (its other
    // required members come with it), and clearing that field again leaves no partial object. A required member the
    // schema gives no valid value to create with (a non-empty string) cannot be filled: those are listed, not failed.
    void requiredMembersFromForms()
    {
        SchemaModel schema;
        QTemporaryDir tmp;
        const QString file = tmp.filePath(QStringLiteral("walk.kbl.json"));
        const QString reportFile = tmp.filePath(QStringLiteral("walk.json"));
        // The schema's "required" errors at or under an object, from yakbd validate -report.
        auto requiredErrors = [&](KblDocument &doc, const QString &obj) {
            QFile f(file);
            if (!f.open(QIODevice::WriteOnly))
                return QStringList{QStringLiteral("cannot write")};
            f.write(doc.bytes());
            f.close();
            QProcess p;
            p.start(program, {QStringLiteral("validate"), QStringLiteral("-target"), QStringLiteral("windows"),
                              QStringLiteral("-report"), reportFile, file});
            p.waitForFinished(60000);
            QFile r(reportFile);
            QStringList out;
            if (!r.open(QIODevice::ReadOnly))
                return QStringList{QStringLiteral("no report")};
            for (const QJsonValue &v : QJsonDocument::fromJson(r.readAll()).object().value(QStringLiteral("entries")).toArray()) {
                const QJsonObject e = v.toObject();
                const QString ptr = e.value(QStringLiteral("where")).toObject().value(QStringLiteral("pointer")).toString();
                const QString message = e.value(QStringLiteral("message")).toString();
                if (e.value(QStringLiteral("kind")).toString() == QLatin1String("kbl.schema")
                    && (ptr == obj || ptr.startsWith(obj + QLatin1Char('/'))) && message.contains(QLatin1String("required")))
                    out << ptr + QStringLiteral(": ") + message;
            }
            return out;
        };
        // The form pages' objects (FormPage::create) and the objects nested in their forms (two levels).
        QStringList objects;
        std::function<void(const QString &, int)> walk = [&](const QString &ptr, int depth) {
            objects << ptr;
            if (depth < 2)
                for (const QVariant &f : schema.fields(schema.schemaFor(ptr)))
                    if (f.toMap().value(QStringLiteral("kind")) == QLatin1String("object"))
                        walk(ptr + QLatin1Char('/') + f.toMap().value(QStringLiteral("name")).toString(), depth + 1);
        };
        walk(QStringLiteral("/metadata"), 0);
        walk(QStringLiteral("/settings"), 0);
        for (const char *t : {"windows", "macos", "xkb", "android", "androidime", "ios", "chromeos", "keyman", "klc", "cldr"})
            walk(QStringLiteral("/targets/") + QLatin1String(t), 0);

        int checked = 0;
        QStringList checkedObjects, unfillable;
        for (const QString &obj : objects) {
            const QStringList required = schema.requiredMembers(obj);
            if (required.isEmpty() || schema.isRequired(obj))
                continue; // nothing to complete, or never missing (metadata)
            for (const QVariant &fv : schema.fields(schema.schemaFor(obj))) {
                const QVariantMap f = fv.toMap();
                const QString kind = f.value(QStringLiteral("kind")).toString();
                const QString member = obj + QLatin1Char('/') + f.value(QStringLiteral("name")).toString();
                const QVariantList known = f.value(QStringLiteral("knownValues")).toList();
                QVariant v;
                if (!known.isEmpty())
                    v = kind == QLatin1String("string") ? QVariant(known.first().toMap().value(QStringLiteral("value")).toString())
                                                        : QVariant(known.first().toMap().value(QStringLiteral("value")).toDouble());
                else if (kind == QLatin1String("integer") || kind == QLatin1String("number"))
                    v = f.value(QStringLiteral("minimum"), 0).toDouble();
                else if (kind == QLatin1String("boolean"))
                    v = true;
                else if (kind == QLatin1String("enum") || kind == QLatin1String("enumSet"))
                    v = kind == QLatin1String("enum") ? QVariant(f.value(QStringLiteral("options")).toStringList().first())
                                                      : QVariant(f.value(QStringLiteral("options")).toStringList().mid(0, 1));
                else if (kind == QLatin1String("string") && f.value(QStringLiteral("pattern")).toString().isEmpty())
                    v = QStringLiteral("x");
                else if (kind == QLatin1String("stringList"))
                    v = QStringList{QStringLiteral("x")};
                else
                    continue; // edited as JSON or by pattern: not a one-value form field here
                KblDocument doc;
                doc.setSchema(&schema);
                QVERIFY(doc.open(data("minimal-qwerty.kbl.json")));
                doc.removeAt(obj);
                QVERIFY(!doc.exists(obj));
                const int n = doc.undoStack()->index();
                doc.setValueAt(member, v);
                QCOMPARE(doc.undoStack()->index(), n + 1);
                bool complete = true;
                for (const QString &r : required)
                    if (!doc.exists(obj + QLatin1Char('/') + r)) {
                        complete = false;
                        unfillable << obj + QLatin1Char('/') + r;
                    }
                if (complete) {
                    const QStringList errors = requiredErrors(doc, obj);
                    QVERIFY2(errors.isEmpty(), qPrintable(member + QStringLiteral(" set alone: ") + errors.join(QStringLiteral("; "))));
                    ++checked;
                    if (!checkedObjects.contains(obj))
                        checkedObjects << obj;
                }
                doc.removeAt(member);
                QVERIFY2(!doc.exists(obj) || (!required.contains(f.value(QStringLiteral("name")).toString())
                                              && doc.countAt(obj) > 0),
                         qPrintable(member + QStringLiteral(" cleared: ") + doc.jsonAt(obj)));
                QVERIFY2(requiredErrors(doc, obj).isEmpty(), qPrintable(member + QStringLiteral(" cleared")));
            }
        }
        unfillable.removeDuplicates();
        qInfo("objects completed: %s (%d fields); no value to create: %s", qPrintable(checkedObjects.join(u' ')), checked,
              qPrintable(unfillable.join(u' ')));
        QVERIFY(checkedObjects.contains(QStringLiteral("/targets/windows/keyboardType")));
    }
};

QTEST_GUILESS_MAIN(TestCli)
#include "tst_cli.moc"
