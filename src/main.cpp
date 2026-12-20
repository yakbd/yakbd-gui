#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/charpicker.h"
#include "ui/mainwindow.h"
#include "ui/platform.h"
#include "ui/wheelguard.h"
#include "updatecheck.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QApplication>
#include <QIcon>
#include <QImage>
#include <QLineEdit>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QAccessibilityHints>
#include <QStyle>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTimer>
#include <QProcess>
#include <QRegularExpression>
#include <cstdio>
#include <memory>

using namespace kbl;

// --self-test FILE: open, edit a key, save, reopen and validate with the CLI, without a window. Used to check
// a package on a machine where nobody watches the screen (CI runners, the Windows guest).
static int selfTest(const QString &file, const QString &target)
{
    auto say = [](const QString &s) { std::printf("%s\n", qPrintable(s)); };
    say(QStringLiteral("YAKBD Editor ") + QStringLiteral(YAKBD_GUI_VERSION));
    KblDocument doc;
    if (!doc.open(file)) {
        say(QStringLiteral("FAIL open: ") + doc.lastError());
        return 1;
    }
    const QByteArray original = doc.bytes();
    QFile in(file);
    in.open(QIODevice::ReadOnly);
    if (in.readAll() != original) {
        say(QStringLiteral("FAIL round trip: the unedited document does not serialise to the file's bytes"));
        return 1;
    }
    say(QStringLiteral("ok   open and byte-exact round trip"));
    QTemporaryDir tmp;
    {
        // Saving an unedited file writes its bytes back unchanged.
        const QString same = tmp.filePath(QStringLiteral("unchanged-") + QFileInfo(file).fileName());
        QFile saved(same);
        if (!doc.saveAs(same) || !saved.open(QIODevice::ReadOnly) || saved.readAll() != original) {
            say(QStringLiteral("FAIL save unchanged: the saved file differs from the opened one"));
            return 1;
        }
        say(QStringLiteral("ok   save unchanged (format version %1)").arg(doc.formatVersion()));
    }
    const QVariantList layers = doc.layers();
    const QVariantList touchSets = doc.touchSets();
    if (layers.isEmpty() && touchSets.isEmpty()) {
        say(QStringLiteral("FAIL the layout has neither hardware layers nor touch layer sets"));
        return 1;
    }
    // Hardware: KeyQ, or the first key the base layer binds (a layout may not have KeyQ), types æ.
    const QStringList bound = doc.keysAt(QStringLiteral("/hardware/layers/0/bindings"));
    const QString key = bound.contains(QLatin1String("KeyQ")) || bound.isEmpty() ? QStringLiteral("KeyQ") : bound.first();
    if (!layers.isEmpty())
        doc.setBinding(0, key, QStringLiteral("text"), QStringLiteral("æ"));
    // Touch: the first key of the first set's first layer gets æ as its last long-press choice.
    const QString touchKey = doc.valueAt(QStringLiteral("/touch/0/layers/0/rows/0/0")).toString();
    const QStringList longPress = doc.touchKey(touchKey).value(QStringLiteral("longPress")).toStringList() + QStringList{QStringLiteral("æ")};
    if (!touchSets.isEmpty())
        doc.setTouchKeyList(touchKey, QStringLiteral("longPressKeyIds"), longPress);
    const QString out = tmp.filePath(QFileInfo(file).fileName());
    if (!doc.saveAs(out)) {
        say(QStringLiteral("FAIL save: ") + doc.lastError());
        return 1;
    }
    KblDocument again;
    if (!again.open(out)
        || (!layers.isEmpty() && again.bindingAt(0, key).value(QStringLiteral("value")).toString() != QStringLiteral("æ"))
        || (!touchSets.isEmpty() && again.touchKey(touchKey).value(QStringLiteral("longPress")).toStringList() != longPress)) {
        say(QStringLiteral("FAIL reopen: the edit is not in the saved file"));
        return 1;
    }
    say(QStringLiteral("ok   edit (%1), save, reopen")
            .arg(QStringList{layers.isEmpty() ? QString() : QStringLiteral("key %1").arg(key),
                             touchSets.isEmpty() ? QString() : QStringLiteral("long press of %1").arg(touchKey)}
                     .filter(QRegularExpression(QStringLiteral("."))).join(QStringLiteral(", "))));
    const QString program = Cli::findProgram({});
    QString problem;
    const QString version = program.isEmpty() ? QString() : Cli::queryVersion(program, &problem);
    if (version.isEmpty()) {
        say(QStringLiteral("FAIL cli: ") + (program.isEmpty() ? QStringLiteral("yakbd not found") : problem));
        return 1;
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    // Without --target: the file's one added build target; a file that adds none is checked for its core.
    QString checked = target;
    if (checked.isEmpty()) {
        QStringList builds;
        for (const QString &m : again.addedTargets())
            if (Cli::isBuildTarget(m))
                builds << m;
        if (builds.size() > 1) {
            say(QStringLiteral("FAIL the file adds several build targets (%1): name one with --target").arg(builds.join(QStringLiteral(", "))));
            return 1;
        }
        checked = builds.value(0);
    }
    const QStringList pick = checked.isEmpty() ? QStringList() : QStringList{QStringLiteral("-target"), checked};
    p.start(program, QStringList{QStringLiteral("validate")} + pick + QStringList{QStringLiteral("-q"), out});
    p.waitForFinished(60000);
    if (p.exitCode() != 0) {
        say(QStringLiteral("FAIL yakbd validate: ") + QString::fromUtf8(p.readAll()));
        return 1;
    }
    say(QStringLiteral("ok   yakbd %1 (%2) validates the saved file for %3")
            .arg(version, QDir::toNativeSeparators(program), checked.isEmpty() ? QStringLiteral("its core") : checked));
    say(QStringLiteral("PASS"));
    return 0;
}

static QString reportCounts(const ReportModel &r)
{
    return QStringLiteral("errors=%1,warnings=%2,losses=%3,defaults=%4")
        .arg(r.errorCount())
        .arg(r.warningCount())
        .arg(r.lossCount())
        .arg(r.defaultCount());
}

// --build DIR: the steps a person takes for the picked target, through the window's own functions (the ones the
// Build dialogs call): the first validation after opening, Build, Build Installer/Archive, then Save As of the
// unedited layout, which must write the opened bytes. One "check" line per step; the exit code says whether all passed.
static bool buildCheck(MainWindow *win, Cli *cli, KblDocument *doc, ReportModel *report, const QString &dir,
                       const QString &file, const QString &requested)
{
    const QString target = cli->target();
    if (target.isEmpty() || (!requested.isEmpty() && requested != target)) {
        std::printf("check target %s FAIL the file does not add it, or the yakbd tool (%s) has no such target\n",
                    qPrintable(requested.isEmpty() ? QStringLiteral("(none)") : requested),
                    qPrintable(cli->available() ? cli->version() : cli->problem()));
        return false;
    }
    const QString outDir = QDir(dir).filePath(target);
    QDir().mkpath(outDir);
    auto failed = std::make_shared<bool>(false);
    auto line = [=](const QString &step, bool ok, const QString &what) {
        if (!ok)
            *failed = true;
        std::printf("check %s %s %s %s\n", qPrintable(step), qPrintable(target), ok ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
    };
    auto finish = [=] {
        QFile in(file), saved(QDir(outDir).filePath(QFileInfo(file).fileName()));
        const bool ok = in.open(QIODevice::ReadOnly) && doc->saveAs(saved.fileName()) && saved.open(QIODevice::ReadOnly)
                        && in.readAll() == saved.readAll();
        line(QStringLiteral("save-unchanged"), ok, QStringLiteral("format version %1").arg(doc->formatVersion()));
        QCoreApplication::exit(*failed ? 1 : 0);
    };
    const QVariantMap info = cli->targetInfo();
    // A target whose build is one file (an APK) gets a file name, the others a folder.
    const bool oneFile = info.value(QStringLiteral("compileOutput")).toString() == QLatin1String("file");
    const QString built = oneFile ? QDir(outDir).filePath(QFileInfo(file).completeBaseName().replace(QStringLiteral(".kbl"), QString())
                                                          + info.value(QStringLiteral("compileSuffix")).toString())
                                  : outDir;
    const QString archive = QDir(outDir).filePath(QFileInfo(file).completeBaseName().replace(QStringLiteral(".kbl"), QString())
                                                  + info.value(QStringLiteral("installerSuffix")).toString());
    QObject::connect(cli, &Cli::finished, win, [=](const QString &op, bool ok, const QString &message) {
        const QString what = message + QStringLiteral(" (") + reportCounts(*report) + QLatin1Char(')');
        if (op == QLatin1String("validate")) {
            line(QStringLiteral("validate"), ok, what);
            win->buildLayout(built);
        } else if (op == QLatin1String("compile")) {
            QStringList made = QDir(outDir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
            const bool there = oneFile ? QFileInfo(built).size() > 0 : !made.isEmpty();
            line(QStringLiteral("build"), ok && there, what + QStringLiteral(" files: ") + made.join(QLatin1Char(',')));
            if (info.value(QStringLiteral("installer")).toBool())
                win->buildArchive(archive);
            else
                finish();
        } else if (op == QLatin1String("installer")) {
            const QFileInfo a(archive);
            line(QStringLiteral("archive"), ok && a.size() > 0,
                 what + QStringLiteral(" %1 (%2 bytes)").arg(a.fileName()).arg(a.size()));
            finish();
        }
    });
    QTimer::singleShot(240000, win, [=] {
        line(QStringLiteral("timeout"), false, QStringLiteral("the steps did not finish in 240 s"));
        QCoreApplication::exit(3);
    });
    return true;
}

int main(int argc, char *argv[])
{
    QGuiApplication::setOrganizationName(QStringLiteral("YAKBD"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("yakbd.github.io"));
    QGuiApplication::setApplicationName(QStringLiteral("YAKBD Editor"));
    QGuiApplication::setApplicationVersion(QStringLiteral(YAKBD_GUI_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.yakbd.gui"));
    // The self-test needs no display: it runs without a GUI application object (no platform plugin).
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "--self-test") == 0) {
            QCoreApplication core(argc, argv);
            const QStringList args = core.arguments();
            QString file, target;
            for (int j = 1; j < args.size(); ++j)
                if (args[j] == QLatin1String("--target") && j + 1 < args.size())
                    target = args[++j];
                else if (!args[j].startsWith(QLatin1String("--")))
                    file = args[j];
            if (file.isEmpty()) {
                std::fprintf(stderr, "--self-test needs a .kbl.json file\n");
                return 2;
            }
            return selfTest(file, target);
        }
#ifdef Q_OS_WIN
    QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings); // QWindowKit's title bar
#endif
    const bool styleGiven = ui::styleArgument(argc, argv); // QApplication removes -style
    QApplication app(argc, argv);
    ui::applyPreferredStyle(styleGiven);
    ui::installWheelGuard(&app); // the wheel scrolls; it never changes a dropdown, spin box, slider or tab
    app.setWindowIcon(QIcon(QStringLiteral(":/yakbd/icons/yakbd.svg")));

    QCommandLineParser cl;
    cl.setApplicationDescription(QStringLiteral("Editor for .kbl.json keyboard layouts"));
    cl.addHelpOption();
    cl.addVersionOption();
    cl.addPositionalArgument(QStringLiteral("file"), QStringLiteral("A layout to open (.kbl.json, .klc, CLDR .xml, .dll)"));
    QCommandLineOption grab(QStringLiteral("grab"), QStringLiteral("Save a screenshot of the window to FILE and quit."), QStringLiteral("file"));
    QCommandLineOption grabDelay(QStringLiteral("grab-delay"), QStringLiteral("Milliseconds before --grab (default 1500)."), QStringLiteral("ms"), QStringLiteral("1500"));
    QCommandLineOption appearance(QStringLiteral("appearance"), QStringLiteral("system, light or dark for this run."), QStringLiteral("mode"));
    QCommandLineOption page(QStringLiteral("page"), QStringLiteral("Page to show: keyboard, touch, deadkeys, metadata, settings, hostLayout, json, or an output the file adds by its member of targets (windows, macos, xkb, android, androidime, ios, chromeos, keyman, qmk, kanata, klc, cldr, via, vial, dof, akl, kbdgen, keyd)."), QStringLiteral("page"));
    QCommandLineOption select(QStringLiteral("select"), QStringLiteral("JSON Pointer to show, as the Problems panel does."), QStringLiteral("pointer"));
    QCommandLineOption size(QStringLiteral("size"), QStringLiteral("Window size WxH."), QStringLiteral("size"));
    QCommandLineOption validate(QStringLiteral("validate"), QStringLiteral("Run yakbd validate after opening."));
    QCommandLineOption selfTestOpt(QStringLiteral("self-test"), QStringLiteral("Open FILE, edit, save, reopen and validate it without a window."));
    QCommandLineOption noSettings(QStringLiteral("no-settings"), QStringLiteral("Do not read or write saved preferences."));
    QCommandLineOption openDialog(QStringLiteral("show-open-dialog"), QStringLiteral("Show the Open dialog after start (for checks of the native dialog)."));
    QCommandLineOption targetOpt(QStringLiteral("target"), QStringLiteral("Target to validate and build for, among those the file adds: windows, macos, xkb, android, androidime, ios, chromeos, keyman, qmk, kanata, keyd (as Layout › Target; with --self-test, the target it validates for; without it, the file's one added build target, or its core when it adds none)."), QStringLiteral("name"));
    QCommandLineOption buildOpt(QStringLiteral("build"), QStringLiteral("Validate, build and build the installer or archive for the target into DIR, save the unedited layout there, print one line per step and quit."), QStringLiteral("dir"));
    QCommandLineOption checkUpdates(QStringLiteral("check-updates"), QStringLiteral("Check for updates after start, as Help › Check for Updates… does."));
    QCommandLineOption picker(QStringLiteral("picker"), QStringLiteral("Open the character picker with QUERY for the selected key's Code points (with --grab: also FILE-picker.png)."), QStringLiteral("query"));
    QCommandLineOption showAllKeys(QStringLiteral("show-all-keys"), QStringLiteral("Keyboard page: show all keys for this run, as its Show all keys box does."));
    cl.addOptions({grab, grabDelay, appearance, page, select, size, validate, selfTestOpt, noSettings, openDialog, targetOpt, buildOpt,
                   checkUpdates, picker, showAllKeys});
    cl.process(app);
    const QStringList files = cl.positionalArguments();

    if (cl.isSet(noSettings) || cl.isSet(grab) || cl.isSet(buildOpt))
        AppSettings::setPersistent(false);
    AppSettings settings;
    settings.setStyleName(app.style()->name(), app.style());
    if (cl.isSet(appearance))
        settings.setAppearance(cl.value(appearance));
    if (cl.isSet(showAllKeys))
        settings.setShowAllKeys(true);
    settings.apply();
    // A contrast theme switched on or off while the editor runs: the style follows (Fusion under high contrast).
    QObject::connect(QGuiApplication::styleHints()->accessibility(), &QAccessibilityHints::contrastPreferenceChanged,
                     &settings, [&settings, styleGiven] {
                         if (ui::applyPreferredStyle(styleGiven)) {
                             settings.setStyleName(QApplication::style()->name(), QApplication::style());
                             settings.apply();
                         }
                     });
    if (cl.isSet(targetOpt))
        settings.setTarget(cl.value(targetOpt));
    KblDocument doc;
    ReportModel report;
    SchemaModel schema;
    Cli cli(&doc, &report, &settings);
    cli.locate();

    MainWindow win(&doc, &report, &schema, &cli, &settings);
    if (cl.isSet(size)) {
        const QStringList wh = cl.value(size).split(QLatin1Char('x'));
        if (wh.size() == 2)
            win.resize(wh[0].toInt(), wh[1].toInt());
    }
    if (!files.isEmpty() && !win.openPath(QFileInfo(files.first()).absoluteFilePath()) && cl.isSet(buildOpt)) {
        std::printf("check open FAIL %s\n", qPrintable(doc.lastError()));
        return 1;
    }
    if (cl.isSet(page) && !win.showPage(cl.value(page)))
        std::fprintf(stderr, "--page %s: no such page\n", qPrintable(cl.value(page)));
    if (cl.isSet(select))
        doc.navigate(cl.value(select));
    // --build waits for the first validation after opening.
    if (cl.isSet(validate) || cl.isSet(buildOpt))
        cli.validate();
    if (cl.isSet(openDialog))
        QTimer::singleShot(800, &win, [&win] { win.showOpenDialog(); });

    if (cl.isSet(buildOpt) && (files.isEmpty()
                                || !buildCheck(&win, &cli, &doc, &report, cl.value(buildOpt),
                                               QFileInfo(files.first()).absoluteFilePath(), cl.value(targetOpt))))
        return 1;

    win.show();
    if (cl.isSet(picker)) {
        auto *p = win.findChild<CharPicker *>();
        auto *field = win.findChild<QLineEdit *>(QStringLiteral("bindingCodePoints"));
        p->openFor(field && field->isVisible() ? field : nullptr);
        p->setQuery(cl.value(picker));
    }
    // The automatic update check (at most once a day, Preferences) only in a run with saved preferences: never
    // under --grab, --build or --no-settings.
    if (cl.isSet(checkUpdates))
        win.updates()->checkNow();
    else if (!cl.isSet(noSettings) && !cl.isSet(grab) && !cl.isSet(buildOpt))
        win.updates()->checkIfDue();
    if (cl.isSet(grab)) {
        const QString out = cl.value(grab);
        QTimer::singleShot(cl.value(grabDelay).toInt(), &app, [&, out] {
            // Under Mica (Windows) the window paints no background of its own: show it over the window colour.
            QImage img = win.grab().toImage();
            if (win.property("yakbdMica").toBool() && !img.isNull()) {
                QImage flat(img.size(), QImage::Format_RGB32);
                flat.setDevicePixelRatio(img.devicePixelRatio());
                flat.fill(QGuiApplication::palette().color(QPalette::Window));
                QPainter(&flat).drawImage(0, 0, img);
                img = flat;
            }
            const bool ok = !img.isNull() && img.save(out);
            if (auto *p = win.findChild<CharPicker *>(); p && p->isVisible()) {
                const QString pout = out.left(out.lastIndexOf(QLatin1Char('.'))) + QStringLiteral("-picker.png");
                std::printf("grab %s %s\n", qPrintable(pout), p->grab().save(pout) ? "saved" : "FAILED");
            }
            std::printf("grab %s %dx%d style=%s platform=%s dark=%d contrast=%d target=%s report=%s %s\n", qPrintable(out),
                        img.width(), img.height(), qPrintable(app.style()->name()),
                        qPrintable(QGuiApplication::platformName()), int(settings.dark()), int(ui::highContrast()),
                        qPrintable(cli.target()), qPrintable(reportCounts(report)), ok ? "saved" : "FAILED");
            std::fflush(stdout);
            QCoreApplication::exit(ok ? 0 : 3);
        });
    }
    return app.exec();
}
