#include "cli.h"

#include "appsettings.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>

namespace kbl {

static QString exeName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("yakbd.exe");
#else
    return QStringLiteral("yakbd");
#endif
}

Cli::Cli(KblDocument *doc, ReportModel *report, AppSettings *settings, QObject *parent)
    : QObject(parent), m_doc(doc), m_report(report), m_settings(settings)
{
    if (m_settings) {
        connect(m_settings, &AppSettings::cliPathChanged, this, &Cli::locate);
        connect(m_settings, &AppSettings::targetChanged, this, &Cli::targetChanged);
    }
    // The outputs the open file adds pick what Layout › Target, Build and Export offer.
    if (m_doc) {
        connect(m_doc, &KblDocument::changed, this, [this] { syncAdded(true); });
        connect(m_doc, &KblDocument::loadedChanged, this, [this] { syncAdded(true); });
    }
}

QString Cli::findProgram(const QString &configured)
{
    const QString env = qEnvironmentVariable("YAKBD_CLI");
    if (!env.isEmpty() && QFileInfo(env).isExecutable())
        return QFileInfo(env).absoluteFilePath();
    if (!configured.isEmpty() && QFileInfo(configured).isExecutable())
        return QFileInfo(configured).absoluteFilePath();
    // The Windows installers put the editor in YAKBD\Editor\ and the CLI in YAKBD\CLI; the Linux and macOS packages
    // put the CLI beside the editor.
    const QDir app(QCoreApplication::applicationDirPath());
    const QString sibling = QDir::cleanPath(app.filePath(QStringLiteral("../CLI/") + exeName()));
    if (QFileInfo(sibling).isExecutable())
        return QDir::toNativeSeparators(sibling);
    const QString beside = app.filePath(exeName());
    if (QFileInfo(beside).isExecutable())
        return beside;
    return QStandardPaths::findExecutable(QStringLiteral("yakbd"));
}

QString Cli::queryVersion(const QString &program, QString *problem)
{
    QProcess p;
    p.start(program, {QStringLiteral("version")});
    if (!p.waitForFinished(10000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        if (problem)
            *problem = QCoreApplication::translate("Cli", "%1 did not answer \"version\"").arg(program);
        p.kill();
        return {};
    }
    const QString out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    static const QRegularExpression re(QStringLiteral("^yakbd (\\d+)\\.(\\d+)\\.(\\d+)(\\S*)"));
    const auto m = re.match(out);
    if (!m.hasMatch()) {
        if (problem)
            *problem = QCoreApplication::translate("Cli", "%1 is not the yakbd tool (it says \"%2\")").arg(program, out);
        return {};
    }
    // Report format 1 of yakbd 0.12 and later 0.x releases (fields only added). 0.13 or later: New and the imports
    // write format 0.13 files, which yakbd 0.12 refuses. The format of the file is yakbd's to check (an error at /kbl).
    if (m.captured(1).toInt() != 0 || m.captured(2).toInt() < 13) {
        if (problem)
            *problem = QCoreApplication::translate("Cli", "yakbd %1 is not supported; use 0.13 or a later 0.x release")
                           .arg(out.mid(6));
        return {};
    }
    if (problem)
        problem->clear();
    return out.mid(6);
}

// ---------------------------------------------------------------------------------------------------------------
// Targets. The editor knows the names and wording of the targets; which of them this CLI builds, which commands each
// has and what they write, it asks the CLI with one `yakbd targets -json` (yakbd-cli docs/commands.md).

namespace {
// The outputs a file can add (SPEC §16: one member of `targets` each), in the spec's order. A build target is built
// with compile/installer (Layout › Target); a format is written by File › Export (`yakbd convert -to <member>`).
// needs: one line of what the output needs from the person beyond the core (Add Build Target…).
struct OutputWords {
    const char *member;
    const char *label;
    bool build;
    const char *filter; // the file type of the installer, of a build that is one file, or of the export
    const char *needs;
};
const OutputWords kOutputs[] = {
    {"windows", QT_TRANSLATE_NOOP("Cli", "Windows"), true, QT_TRANSLATE_NOOP("Cli", "Windows programs"),
     QT_TRANSLATE_NOOP("Cli", "Layout DLLs and an installer. Optional: a Windows language (LANGID); without one the "
                              "installer uses the user's keyboard language.")},
    {"klc", QT_TRANSLATE_NOOP("Cli", "MSKLC .klc"), false, QT_TRANSLATE_NOOP("Cli", "MSKLC source files"),
     QT_TRANSLATE_NOOP("Cli", "An MSKLC source file. Reads the Windows settings when Windows is added too.")},
    {"cldr", QT_TRANSLATE_NOOP("Cli", "CLDR Keyboard"), false, QT_TRANSLATE_NOOP("Cli", "CLDR keyboards"),
     QT_TRANSLATE_NOOP("Cli", "A CLDR Keyboard 3.0 file. Optional: its locale and conformsTo.")},
    {"macos", QT_TRANSLATE_NOOP("Cli", "macOS"), true, QT_TRANSLATE_NOOP("Cli", "Zip archives"),
     QT_TRANSLATE_NOOP("Cli", "A .keylayout in a bundle. Optional: names and the bundle ID.")},
    {"xkb", QT_TRANSLATE_NOOP("Cli", "Linux (XKB)"), true, QT_TRANSLATE_NOOP("Cli", "Archives"),
     QT_TRANSLATE_NOOP("Cli", "XKB symbols and Compose files. Optional: the symbols name and registry entry.")},
    {"android", QT_TRANSLATE_NOOP("Cli", "Android (physical)"), true, QT_TRANSLATE_NOOP("Cli", "Android apps"),
     QT_TRANSLATE_NOOP("Cli", "A key character map and the manifest receiver of an Android app. Optional: package name and label.")},
    {"androidime", QT_TRANSLATE_NOOP("Cli", "Android (on-screen)"), true, QT_TRANSLATE_NOOP("Cli", "Android apps"),
     QT_TRANSLATE_NOOP("Cli", "The sources of an input method. Needs touch layers (Layout › Derive Touch Layout "
                              "from Hardware makes them).")},
    {"ios", QT_TRANSLATE_NOOP("Cli", "iOS"), true, QT_TRANSLATE_NOOP("Cli", "Files"),
     QT_TRANSLATE_NOOP("Cli", "The sources of a keyboard extension. Needs touch layers (Layout › Derive Touch Layout "
                              "from Hardware makes them).")},
    {"chromeos", QT_TRANSLATE_NOOP("Cli", "ChromeOS"), true, QT_TRANSLATE_NOOP("Cli", "Zip archives"),
     QT_TRANSLATE_NOOP("Cli", "An input-method extension. Optional: its name, ID and language.")},
    {"keyman", QT_TRANSLATE_NOOP("Cli", "Keyman"), true, QT_TRANSLATE_NOOP("Cli", "Keyman packages"),
     QT_TRANSLATE_NOOP("Cli", "A Keyman package. Optional: keyboard and package IDs, languages.")},
    {"qmk", QT_TRANSLATE_NOOP("Cli", "QMK"), true, QT_TRANSLATE_NOOP("Cli", "QMK keymaps"),
     QT_TRANSLATE_NOOP("Cli", "A keymap.json. Needs the board (from its info.json) and a host table (the layout of "
                              "the computer the keyboard is plugged into).")},
    {"via", QT_TRANSLATE_NOOP("Cli", "VIA"), false, QT_TRANSLATE_NOOP("Cli", "VIA layouts"),
     QT_TRANSLATE_NOOP("Cli", "A VIA layout file. Needs QMK added and the board's USB vendor and product IDs.")},
    {"vial", QT_TRANSLATE_NOOP("Cli", "Vial"), false, QT_TRANSLATE_NOOP("Cli", "Vial layouts"),
     QT_TRANSLATE_NOOP("Cli", "A Vial layout file. Needs QMK added (the board and its layers).")},
    {"kanata", QT_TRANSLATE_NOOP("Cli", "Kanata"), true, QT_TRANSLATE_NOOP("Cli", "Kanata configurations"),
     QT_TRANSLATE_NOOP("Cli", "A .kbd configuration. Needs a host table (the layout of the computer Kanata runs on).")},
    {"dof", QT_TRANSLATE_NOOP("Cli", "dof"), false, QT_TRANSLATE_NOOP("Cli", "dof layouts"),
     QT_TRANSLATE_NOOP("Cli", "A .dof layout file. Optional: board, fingering and languages.")},
    {"akl", QT_TRANSLATE_NOOP("Cli", "akl.gg"), false, QT_TRANSLATE_NOOP("Cli", "akl.gg layouts"),
     QT_TRANSLATE_NOOP("Cli", "An akl.gg layout file. Optional: the board.")},
    {"kbdgen", QT_TRANSLATE_NOOP("Cli", "kbdgen"), false, QT_TRANSLATE_NOOP("Cli", "kbdgen bundles"),
     QT_TRANSLATE_NOOP("Cli", "A kbdgen bundle (a folder). Optional: package IDs and the macOS bundle name.")},
    {"keyd", QT_TRANSLATE_NOOP("Cli", "keyd"), true, QT_TRANSLATE_NOOP("Cli", "Archives"),
     QT_TRANSLATE_NOOP("Cli", "A keyd configuration (.conf) and the compose lines of its characters. Optional: the "
                              "keyboards it applies to and its section name. New in format 0.13.")},
};
// What File › Import calls the formats yakbd reads (`targets -json` formats[]; yakbd-cli docs/commands.md).
struct ImportWords {
    const char *format;
    const char *label;
};
const ImportWords kImports[] = {
    {"dll", QT_TRANSLATE_NOOP("Cli", "Windows Layout DLL")},
    {"klc", QT_TRANSLATE_NOOP("Cli", "MSKLC Source")},
    {"keylayout", QT_TRANSLATE_NOOP("Cli", "macOS Keyboard Layout")},
    {"xkb", QT_TRANSLATE_NOOP("Cli", "XKB Symbols File")},
    {"kcm", QT_TRANSLATE_NOOP("Cli", "Android Key Character Map")},
    {"kmn", QT_TRANSLATE_NOOP("Cli", "Keyman Source")},
    {"keymantouch", QT_TRANSLATE_NOOP("Cli", "Keyman Touch Layout")},
    {"kps", QT_TRANSLATE_NOOP("Cli", "Keyman Package Source")},
    {"kbdgen", QT_TRANSLATE_NOOP("Cli", "kbdgen Bundle")},
    {"cldr", QT_TRANSLATE_NOOP("Cli", "CLDR Keyboard")},
    {"qmk", QT_TRANSLATE_NOOP("Cli", "QMK keymap.json")},
    {"dof", QT_TRANSLATE_NOOP("Cli", "dof Layout")},
    {"akl", QT_TRANSLATE_NOOP("Cli", "akl.gg Layout")},
    {"keyd", QT_TRANSLATE_NOOP("Cli", "keyd Configuration")},
};
// The targets whose pin can derive a touch layout from the hardware layers (rule touchFromHardware), in the order
// the editor asks them.
const char *const kDeriveTargets[] = {"androidime", "ios"};
} // namespace

QString Cli::targetLabel(const QString &name) const
{
    for (const auto &t : kOutputs)
        if (name == QLatin1String(t.member))
            return QCoreApplication::translate("Cli", t.label);
    return name;
}

QVariantList Cli::outputs()
{
    QVariantList out;
    for (const auto &t : kOutputs)
        out << QVariantMap{{QStringLiteral("member"), QLatin1String(t.member)},
                           {QStringLiteral("label"), QCoreApplication::translate("Cli", t.label)},
                           {QStringLiteral("build"), t.build},
                           {QStringLiteral("needs"), QCoreApplication::translate("Cli", t.needs)}};
    return out;
}

bool Cli::isBuildTarget(const QString &member)
{
    for (const auto &t : kOutputs)
        if (member == QLatin1String(t.member))
            return t.build;
    return false;
}

void Cli::loadTargets()
{
    m_targets.clear();
    m_formats.clear();
    if (available())
        m_targets = listedTargets(&m_formats);
    syncAdded(false);
}

// The entry of targets for one target, from what the CLI says it has.
static QVariantMap targetEntry(const OutputWords &t, const QString &label, bool pin, bool installer, const QString &installerSuffix,
                               const QString &compileKind, const QString &compileSuffix)
{
    const QString name = QLatin1String(t.member);
    QVariantMap info{{QStringLiteral("name"), name}, {QStringLiteral("label"), label}};
    info[QStringLiteral("pin")] = pin;
    info[QStringLiteral("installer")] = installer;
    info[QStringLiteral("installerSuffix")] = installerSuffix;
    info[QStringLiteral("installerFilter")] = QCoreApplication::translate("Cli", t.filter);
    // compileKind: "dir" (a folder the build goes into), "folder" (the folder the build becomes; the editor builds it
    // into a new folder inside the one picked) or "file".
    const bool file = compileKind == QLatin1String("file");
    info[QStringLiteral("compileOutput")] = file ? QStringLiteral("file") : QStringLiteral("folder");
    info[QStringLiteral("compileOwnFolder")] = compileKind == QLatin1String("folder");
    info[QStringLiteral("compileSuffix")] = file ? compileSuffix : QString();
    info[QStringLiteral("compileFilter")] = QCoreApplication::translate("Cli", t.filter);
    // A build that is one file of the installer's type is its own installer (an Android APK): one command is enough.
    if (file && !compileSuffix.isEmpty() && compileSuffix == installerSuffix)
        info[QStringLiteral("installer")] = false;
    info[QStringLiteral("derive")] = false;
    for (const char *d : kDeriveTargets)
        if (name == QLatin1String(d))
            info[QStringLiteral("derive")] = pin;
    return info;
}

QVariantList Cli::listedTargets(QVariantList *formats) const
{
    QProcess p;
    p.start(m_program, {QStringLiteral("targets"), QStringLiteral("-json")});
    if (!p.waitForFinished(10000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        p.kill();
        p.waitForFinished(1000);
        return {};
    }
    const QJsonObject root = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    const int listFormat = root.value(QStringLiteral("format")).toInt(); // 2 adds "outputs"; targets and formats are as in 1
    if (listFormat != 1 && listFormat != 2)
        return {};
    if (formats)
        for (const QJsonValue &v : root.value(QStringLiteral("formats")).toArray())
            *formats << v.toObject().toVariantMap();
    QHash<QString, QJsonObject> byName;
    for (const QJsonValue &v : root.value(QStringLiteral("targets")).toArray())
        byName.insert(v.toObject().value(QStringLiteral("name")).toString(), v.toObject());
    QVariantList out;
    for (const auto &t : kOutputs) {
        const QString name = QLatin1String(t.member);
        if (!t.build || !byName.contains(name))
            continue;
        const QJsonObject cmds = byName.value(name).value(QStringLiteral("commands")).toObject();
        if (!cmds.contains(QStringLiteral("validate")))
            continue;
        const QJsonObject compile = cmds.value(QStringLiteral("compile")).toObject();
        const QJsonObject installer = cmds.value(QStringLiteral("installer")).toObject();
        out << targetEntry(t, targetLabel(name), cmds.contains(QStringLiteral("pin")), cmds.contains(QStringLiteral("installer")),
                           installer.value(QStringLiteral("suffix")).toString(), compile.value(QStringLiteral("output")).toString(),
                           compile.value(QStringLiteral("suffix")).toString());
    }
    return out;
}

QVariantList Cli::addedTargets() const
{
    QVariantList out;
    for (const QVariant &t : m_targets)
        if (m_added.contains(t.toMap().value(QStringLiteral("name")).toString()))
            out << t;
    return out;
}

void Cli::syncAdded(bool notify)
{
    const QStringList added = m_doc && m_doc->loaded() ? m_doc->addedTargets() : QStringList();
    if (added == m_added && notify)
        return;
    const QString before = target();
    m_added = added;
    if (!notify)
        return;
    emit addedTargetsChanged();
    if (target() != before)
        emit targetChanged();
}

QString Cli::target() const
{
    // The picked target while the file adds it; else the file's first added build target; none: "".
    const QString want = m_settings ? m_settings->target() : m_pick;
    const QVariantList added = addedTargets();
    for (const QVariant &t : added)
        if (t.toMap().value(QStringLiteral("name")).toString() == want)
            return want;
    return added.isEmpty() ? QString() : added.first().toMap().value(QStringLiteral("name")).toString();
}

void Cli::setTarget(const QString &name)
{
    if (m_settings) {
        m_settings->setTarget(name);
        return;
    }
    if (name != m_pick) {
        m_pick = name;
        emit targetChanged();
    }
}

QVariantMap Cli::targetInfo() const
{
    const QString name = target();
    for (const QVariant &t : m_targets)
        if (t.toMap().value(QStringLiteral("name")).toString() == name)
            return t.toMap();
    return {};
}

bool Cli::hasTarget(const QString &name) const
{
    for (const QVariant &t : m_targets)
        if (t.toMap().value(QStringLiteral("name")).toString() == name)
            return true;
    return false;
}

QVariantMap Cli::format(const QString &name) const
{
    for (const QVariant &f : m_formats)
        if (f.toMap().value(QStringLiteral("name")).toString() == name)
            return f.toMap();
    return {};
}

QVariantList Cli::exportFormats() const
{
    // The formats among the outputs (not built by compile), that this yakbd writes; only the added ones are offered.
    QVariantList out;
    for (const auto &t : kOutputs) {
        const QVariantMap f = format(QLatin1String(t.member));
        if (t.build || !f.value(QStringLiteral("write")).toBool())
            continue;
        out << QVariantMap{{QStringLiteral("format"), QLatin1String(t.member)},
                           {QStringLiteral("label"), QCoreApplication::translate("Cli", t.label)},
                           {QStringLiteral("suffix"), f.value(QStringLiteral("suffix")).toString()},
                           {QStringLiteral("folder"), f.value(QStringLiteral("folder")).toBool()},
                           {QStringLiteral("filter"), QCoreApplication::translate("Cli", t.filter)},
                           {QStringLiteral("added"), m_added.contains(QLatin1String(t.member))}};
    }
    return out;
}

QVariantList Cli::importFormats() const
{
    QVariantList out;
    for (const auto &w : kImports) {
        const QVariantMap f = format(QLatin1String(w.format));
        if (!f.value(QStringLiteral("read")).toBool())
            continue;
        QVariantMap e = f;
        e[QStringLiteral("format")] = QLatin1String(w.format);
        e[QStringLiteral("label")] = QCoreApplication::translate("Cli", w.label);
        out << e;
    }
    return out;
}

QString Cli::deriveTarget() const
{
    for (const char *d : kDeriveTargets)
        for (const QVariant &t : m_targets)
            if (t.toMap().value(QStringLiteral("name")).toString() == QLatin1String(d) && t.toMap().value(QStringLiteral("derive")).toBool())
                return QLatin1String(d);
    return {};
}

QStringList Cli::targetArgs() const
{
    const QString t = target();
    return t.isEmpty() ? QStringList() : QStringList{QStringLiteral("-target"), t};
}

void Cli::locate()
{
    m_program = findProgram(m_settings ? m_settings->cliPath() : QString());
    m_version.clear();
    m_problem.clear();
    if (m_program.isEmpty())
        m_problem = tr("The yakbd command-line tool was not found next to the editor or on the PATH.");
    else
        m_version = queryVersion(m_program, &m_problem);
    loadTargets();
    emit programChanged();
    emit targetChanged();
}

bool Cli::isKblFile(const QString &path)
{
    // name.kbl.json, or a browser's second download of it: name.kbl (1).json
    static const QRegularExpression kbl(QStringLiteral(R"(\.kbl( \(\d+\))?\.json$)"), QRegularExpression::CaseInsensitiveOption);
    return kbl.match(path).hasMatch();
}

QString Cli::formatMessage(const QString &path) const
{
    // `yakbd validate` reports a file of a format version it does not read as an error at /kbl.
    if (!available())
        return {};
    QTemporaryDir tmp(QDir::temp().filePath(QStringLiteral("yakbd-gui-XXXXXX")));
    const QString report = tmp.filePath(QStringLiteral("report.json"));
    QProcess p;
    p.start(m_program, {QStringLiteral("validate"), QStringLiteral("-report"), report, path});
    if (!p.waitForFinished(20000)) {
        p.kill();
        p.waitForFinished(1000);
        return {};
    }
    QFile f(report);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("entries")).toArray()) {
        const QJsonObject e = v.toObject();
        if (e.value(QStringLiteral("severity")).toString() == QLatin1String("error")
            && e.value(QStringLiteral("where")).toObject().value(QStringLiteral("pointer")).toString() == QLatin1String("/kbl"))
            return e.value(QStringLiteral("message")).toString();
    }
    return {};
}

bool Cli::isQmkKeymap(const QString &path)
{
    const QString name = QFileInfo(path).fileName().toLower();
    return name == QLatin1String("keymap.json") || name.endsWith(QLatin1String(".keymap.json"));
}

void Cli::appendLog(const QString &text)
{
    m_log += text;
    if (!m_log.endsWith(QLatin1Char('\n')))
        m_log += QLatin1Char('\n');
    if (m_log.size() > 200000)
        m_log = m_log.right(150000);
    emit logChanged();
}

void Cli::clearLog()
{
    m_log.clear();
    emit logChanged();
}

void Cli::cancel()
{
    if (m_proc)
        m_proc->kill();
}

bool Cli::start(const QString &op, const QStringList &args, bool writeDocument)
{
    if (busy())
        return false;
    if (!available()) {
        emit finished(op, false, m_problem.isEmpty() ? tr("The yakbd tool is not available") : m_problem);
        return false;
    }
    if (writeDocument) {
        QFile f(m_docFile);
        if (!f.open(QIODevice::WriteOnly) || f.write(m_doc->bytes()) < 0) {
            emit finished(op, false, tr("Cannot write a temporary copy of the layout"));
            return false;
        }
    }
    m_op = op;
    m_proc = new QProcess(this);
    m_proc->setWorkingDirectory(m_tmp->path());
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::finished, this, &Cli::onFinished);
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            onFinished(-1, QProcess::CrashExit);
    });
    QStringList shown;
    for (const QString &a : args)
        shown << (a.contains(QLatin1Char(' ')) ? QLatin1Char('"') + a + QLatin1Char('"') : a);
    appendLog(QStringLiteral("$ yakbd ") + shown.join(QLatin1Char(' ')));
    m_proc->start(m_program, args);
    emit busyChanged();
    return true;
}

bool Cli::waitForFinished(int msecs)
{
    if (!m_proc)
        return true;
    QPointer<QProcess> p = m_proc;
    p->waitForFinished(msecs);
    QCoreApplication::processEvents();
    return !m_proc;
}

static std::unique_ptr<QTemporaryDir> newTemp()
{
    auto t = std::make_unique<QTemporaryDir>(QDir::temp().filePath(QStringLiteral("yakbd-gui-XXXXXX")));
    return t;
}

bool Cli::validate()
{
    if (!m_doc->loaded() || busy())
        return false;
    m_tmp = newTemp();
    m_docFile = m_tmp->filePath(m_doc->fileNameForCli());
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_runTarget = target();
    return start(QStringLiteral("validate"),
                 QStringList{QStringLiteral("validate")} + targetArgs()
                     + QStringList{QStringLiteral("-report"), m_reportFile, m_docFile},
                 true);
}

bool Cli::importLayout(const QString &path, bool langIdAuto, const QStringList &extra, const QString &format)
{
    if (busy())
        return false;
    m_importAuto = langIdAuto;
    m_tmp = newTemp();
    m_importSource = QFileInfo(path).absoluteFilePath();
    // An input of several layouts (a .kps, a kbdgen bundle) makes this a folder of <name>.kbl.json files, and the
    // report a folder of <name>.report.json (yakbd-cli docs/commands.md, convert).
    QString base = QFileInfo(path).fileName();
    if (const int dot = base.indexOf(QLatin1Char('.')); dot > 0)
        base.truncate(dot);
    m_docFile = m_tmp->filePath(base + QStringLiteral(".kbl.json"));
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_importDir.clear();
    m_importReports.clear();
    m_runTarget.clear();
    QStringList args{QStringLiteral("convert"), QStringLiteral("-report"), m_reportFile};
    if (!format.isEmpty())
        args << QStringLiteral("-from") << format;
    if (langIdAuto)
        args << QStringLiteral("-langid") << QStringLiteral("auto");
    return start(QStringLiteral("import"), args + extra + QStringList{m_importSource, m_docFile}, false);
}

bool Cli::takeImported(const QString &layout)
{
    // One layout of an import of several: its file and its report, as an import of one.
    if (busy() || m_importDir.isEmpty() || layout.isEmpty())
        return false;
    const QString file = QDir(m_importDir).filePath(layout + QStringLiteral(".kbl.json"));
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)
        || !m_doc->loadBytes(f.readAll(), QFileInfo(m_importSource).dir().filePath(QFileInfo(file).fileName()), true)) {
        emit finished(QStringLiteral("import"), false, tr("The converted file could not be read: %1").arg(m_doc->lastError()));
        return false;
    }
    if (QFile rf(QDir(m_importReports).filePath(layout + QStringLiteral(".report.json"))); rf.open(QIODevice::ReadOnly))
        m_report->load(rf.readAll(), QStringLiteral("import"));
    m_reportTarget.clear();
    emit reportTargetChanged();
    emit imported(m_importSource);
    emit finished(QStringLiteral("import"), true,
                  tr("Imported %1 from %2; save it as a .kbl.json file").arg(layout, QFileInfo(m_importSource).fileName()));
    return true;
}

bool Cli::writeCopyWith(const QString &member, bool onLossAccept)
{
    QJsonObject root = QJsonDocument::fromJson(m_doc->bytes()).object();
    if (root.isEmpty())
        return false;
    QJsonObject targets = root.value(QStringLiteral("targets")).toObject();
    QJsonObject t = targets.value(member).toObject();
    if (onLossAccept)
        t[QStringLiteral("onLoss")] = QJsonObject{{QStringLiteral("default"), QStringLiteral("accept")}};
    targets[member] = t;
    root[QStringLiteral("targets")] = targets;
    QFile f(m_docFile);
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(root).toJson()) >= 0;
}

bool Cli::pinDefaults()
{
    if (!m_doc->loaded() || busy())
        return false;
    m_tmp = newTemp();
    m_docFile = m_tmp->filePath(m_doc->fileNameForCli());
    m_pinOut = m_tmp->filePath(QStringLiteral("pinned.kbl.json"));
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_runTarget = target();
    return start(QStringLiteral("pin"),
                 QStringList{QStringLiteral("pin")} + targetArgs()
                     + QStringList{QStringLiteral("-report"), m_reportFile, m_docFile, m_pinOut},
                 true);
}

bool Cli::compile(const QString &outputFolder)
{
    if (!m_doc->loaded() || busy())
        return false;
    m_tmp = newTemp();
    m_docFile = m_tmp->filePath(m_doc->fileNameForCli());
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_runTarget = target();
    m_outPath = QFileInfo(outputFolder).absoluteFilePath(); // the CLI runs in a temporary folder
    if (targetInfo().value(QStringLiteral("compileOwnFolder")).toBool()) {
        // The build is a folder of its own (an Xcode project): a new one, named after the layout and the target, so
        // that nothing in the picked folder is overwritten.
        QString base = m_doc->fileNameForCli();
        base.chop(int(qstrlen(".kbl.json")));
        m_outPath = QDir(m_outPath).filePath(base + QLatin1Char('-') + target());
    }
    return start(QStringLiteral("compile"),
                 QStringList{QStringLiteral("compile")} + targetArgs()
                     + QStringList{QStringLiteral("-o"), m_outPath, QStringLiteral("-report"), m_reportFile, m_docFile},
                 true);
}

bool Cli::buildInstaller(const QString &outputFile)
{
    if (!m_doc->loaded() || busy())
        return false;
    m_tmp = newTemp();
    m_docFile = m_tmp->filePath(m_doc->fileNameForCli());
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_runTarget = target();
    m_outPath = QFileInfo(outputFile).absoluteFilePath();
    return start(QStringLiteral("installer"),
                 QStringList{QStringLiteral("installer")} + targetArgs()
                     + QStringList{QStringLiteral("-o"), m_outPath, QStringLiteral("-report"), m_reportFile, m_docFile},
                 true);
}

bool Cli::deriveTouch()
{
    const QString from = deriveTarget();
    if (!m_doc->loaded() || busy() || from.isEmpty())
        return false;
    m_tmp = newTemp();
    m_docFile = m_tmp->filePath(m_doc->fileNameForCli());
    m_pinOut = m_tmp->filePath(QStringLiteral("pinned.kbl.json"));
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_runTarget = from;
    // The touch layout is core (SPEC §9.4): the pin runs on a copy that adds the target, and only the touch sets and
    // their keys come back.
    if (!writeCopyWith(from, false)) {
        emit finished(QStringLiteral("derive"), false, tr("The layout is not valid JSON; fix it on the JSON page first"));
        return false;
    }
    return start(QStringLiteral("derive"),
                 {QStringLiteral("pin"), QStringLiteral("-target"), from, QStringLiteral("-report"), m_reportFile, m_docFile, m_pinOut},
                 false);
}

bool Cli::exportLayout(const QString &format, const QString &outputFile)
{
    if (!m_doc->loaded() || busy())
        return false;
    m_tmp = newTemp();
    m_docFile = m_tmp->filePath(m_doc->fileNameForCli());
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_runTarget = target();
    m_outPath = QFileInfo(outputFile).absoluteFilePath();
    return start(QStringLiteral("export"),
                 {QStringLiteral("convert"), QStringLiteral("-to"), format, QStringLiteral("-report"), m_reportFile, m_docFile, m_outPath},
                 true);
}

bool Cli::fill(const QString &what, const QString &file, const QString &layoutMacro, const QString &keyboard)
{
    const bool board = what == QLatin1String("board");
    if (!m_doc->loaded() || busy() || (!board && what != QLatin1String("host")))
        return false;
    if (!available()) {
        emit finished(QStringLiteral("fill"), false, m_problem.isEmpty() ? tr("The yakbd tool is not available") : m_problem);
        return false;
    }
    // pin reads the file and the picked file and writes the filled file; it writes nothing while the file has an
    // error for the target. The copy it reads adds the target (qmk for a board; kanata, which needs no board, for the
    // host table, core data that both read) and accepts its losses (targets.<target>.onLoss): a fill needs what the
    // tool reads from the picked file, not a build that passes. Only the filled members come back into the document.
    const QString target = board ? QStringLiteral("qmk") : QStringLiteral("kanata");
    // A board without its QMK keyboard name is not read (qmk.boardMissing); the name is not filled from the board
    // (info.json does not hold it), so the copy gets a stand-in that does not come back.
    const bool standIn = board && keyboard.isEmpty() && m_doc->valueAt(QStringLiteral("/targets/qmk/keyboard")).toString().isEmpty();
    m_tmp = newTemp();
    m_docFile = m_tmp->filePath(m_doc->fileNameForCli());
    m_pinOut = m_tmp->filePath(QStringLiteral("filled.kbl.json"));
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    if (!writeCopyWith(target, true)) {
        emit finished(QStringLiteral("fill"), false, tr("The layout is not valid JSON; fix it on the JSON page first"));
        return false;
    }
    m_runTarget = target;
    m_fill = what;
    m_fillSource = QFileInfo(file).absoluteFilePath();
    m_fillKeyboard = board && !keyboard.isEmpty();
    QStringList args{QStringLiteral("pin"), QStringLiteral("-target"), target, board ? QStringLiteral("-board") : QStringLiteral("-host"),
                     m_fillSource};
    if (board && !layoutMacro.isEmpty())
        args << QStringLiteral("-board-layout") << layoutMacro;
    if (standIn || m_fillKeyboard)
        args << QStringLiteral("-keyboard") << (standIn ? QStringLiteral("board") : keyboard);
    return start(QStringLiteral("fill"), args + QStringList{QStringLiteral("-report"), m_reportFile, m_docFile, m_pinOut}, false);
}

void Cli::onFinished(int exitCode, QProcess::ExitStatus status)
{
    if (!m_proc)
        return;
    const QString output = QString::fromUtf8(m_proc->readAll());
    const QString op = m_op;
    m_proc->deleteLater();
    m_proc = nullptr;
    m_op.clear();
    if (!output.isEmpty())
        appendLog(output);
    emit busyChanged();

    if (exitCode < 0 || status != QProcess::NormalExit) {
        appendLog(tr("yakbd did not run to the end"));
        emit finished(op, false, tr("The yakbd tool stopped unexpectedly"));
        return;
    }
    if (exitCode == 2) {
        // Usage error: the GUI built a command line this CLI does not take, or the input is not one it reads. Its last
        // "yakbd <command>: " line says why.
        QString why;
        const QStringList lines = output.split(QLatin1Char('\n'));
        for (auto it = lines.crbegin(); it != lines.crend() && why.isEmpty(); ++it)
            if (it->startsWith(QLatin1String("yakbd ")) && it->indexOf(QLatin1String(": ")) > 0)
                why = it->mid(it->indexOf(QLatin1String(": ")) + 2).trimmed();
        emit finished(op, false, why.isEmpty() ? tr("yakbd did not accept the command (exit 2); see Output") : why);
        return;
    }
    const bool ok = exitCode == 0;
    QString message;
    if (op == QLatin1String("import") && ok && QFileInfo(m_docFile).isDir()) {
        // Several layouts: the person picks one (takeImported).
        m_importDir = m_docFile;
        m_importReports = m_reportFile;
        QStringList layouts;
        for (const QString &n : QDir(m_importDir).entryList({QStringLiteral("*.kbl.json")}, QDir::Files, QDir::Name))
            layouts << n.chopped(int(qstrlen(".kbl.json")));
        if (layouts.size() == 1) {
            takeImported(layouts.first());
            return;
        }
        emit finished(QStringLiteral("importChoice"), true, tr("%1 holds %n layout(s); pick one", nullptr, int(layouts.size())).arg(QFileInfo(m_importSource).fileName()));
        emit importChoice(m_importSource, layouts);
        return;
    }
    if (op == QLatin1String("import") && ok) {
        QFile f(m_docFile);
        if (f.open(QIODevice::ReadOnly)
            && m_doc->loadBytes(f.readAll(), QFileInfo(m_importSource).dir().filePath(QFileInfo(m_docFile).fileName()), true)) {
            emit imported(m_importSource);
            message = tr("Imported %1; save it as a .kbl.json file").arg(QFileInfo(m_importSource).fileName());
        } else {
            message = tr("The converted file could not be read: %1").arg(m_doc->lastError());
        }
    }
    if (QFile rf(m_reportFile); rf.open(QIODevice::ReadOnly))
        m_report->load(rf.readAll(), op);
    m_reportTarget = m_runTarget;
    emit reportTargetChanged();
    const bool windows = m_runTarget.isEmpty() || m_runTarget == QLatin1String("windows");
    const QString label = targetLabel(m_runTarget);
    if (op == QLatin1String("pin") && ok) {
        QFile f(m_pinOut);
        ParseError e;
        JPtr pinned = f.open(QIODevice::ReadOnly) ? parseValue(f.readAll(), &e) : JPtr();
        const int n = pinned ? m_doc->mergeMissing(pinned, windows ? tr("Pin defaults") : tr("Pin %1 defaults").arg(label)) : 0;
        message = n ? tr("Pinned %n default choice(s) into the file", nullptr, n) : tr("Nothing to pin: every choice is in the file");
    }
    if (op == QLatin1String("fill") && ok) {
        QFile f(m_pinOut);
        ParseError e;
        JPtr filled = f.open(QIODevice::ReadOnly) ? parseValue(f.readAll(), &e) : JPtr();
        const QString from = QFileInfo(m_fillSource).fileName();
        int n = 0;
        if (filled && m_fill == QLatin1String("board")) {
            // The keys as the board gives them: the keycodes pin chose by rule stay out of the file.
            if (JPtr keys = resolve(filled, QStringLiteral("/targets/qmk/keys")); keys && keys->type == JNode::Array)
                for (const JPtr &k : keys->items)
                    if (k->type == JNode::Object)
                        k->members.erase(std::remove_if(k->members.begin(), k->members.end(),
                                                        [](const JMember &m) { return m.key == QLatin1String("keycode"); }),
                                         k->members.end());
            QStringList members{QStringLiteral("/targets/qmk/layout"), QStringLiteral("/targets/qmk/keys"),
                                QStringLiteral("/targets/via/vendorId"), QStringLiteral("/targets/via/productId")};
            if (m_fillKeyboard)
                members.prepend(QStringLiteral("/targets/qmk/keyboard"));
            n = m_doc->takeFrom(filled, members, QStringLiteral("/positions"), tr("Fill board from %1").arg(from));
            message = n ? tr("Filled %1 and %n key(s) from %2", nullptr, m_doc->countAt(QStringLiteral("/targets/qmk/keys")))
                              .arg(m_doc->valueAt(QStringLiteral("/targets/qmk/layout")).toString(), from)
                        : tr("The file has the board of %1 already").arg(from);
        } else if (filled) {
            n = m_doc->takeFrom(filled, {QStringLiteral("/hostLayout")}, {}, tr("Fill host table from %1").arg(from));
            message = n ? tr("Filled the host table: %n character(s) from %1", nullptr,
                             m_doc->countAt(QStringLiteral("/hostLayout/characters")))
                              .arg(from)
                        : tr("The file has the host table of %1 already").arg(from);
        }
    }
    if (op == QLatin1String("export") && ok)
        message = tr("Exported %1").arg(QDir::toNativeSeparators(m_outPath));
    if (op == QLatin1String("derive") && ok) {
        QFile f(m_pinOut);
        ParseError e;
        JPtr pinned = f.open(QIODevice::ReadOnly) ? parseValue(f.readAll(), &e) : JPtr();
        // Only the touch layout and the keys it uses; the target's other defaults stay out of the file.
        JPtr part = JNode::makeObject();
        for (const char *m : {"keys", "touch"})
            if (JPtr v = pinned ? pinned->member(QLatin1String(m)) : JPtr())
                part->members.push_back(JMember{QLatin1String(m), quoteString(QLatin1String(m)), -1, v});
        const bool had = m_doc->exists(QStringLiteral("/touch"));
        const int n = had || part->members.empty() ? 0 : m_doc->mergeMissing(part, tr("Derive touch layout"));
        message = n ? tr("Derived a touch layout from the hardware layers") : had ? tr("The layout has touch layer sets already")
                                                                                  : tr("No touch layout could be derived; see Problems");
    }
    // A command that fails without a report error says why on its last "yakbd <command>: " line (no kmc).
    QString reason;
    if (!ok) {
        const QString prefix = QStringLiteral("yakbd %1: ")
                                   .arg(op == QLatin1String("fill") ? QStringLiteral("pin") : op == QLatin1String("export") ? QStringLiteral("convert") : op);
        const QStringList lines = output.split(QLatin1Char('\n'));
        for (auto it = lines.crbegin(); it != lines.crend() && reason.isEmpty(); ++it)
            if (it->startsWith(prefix))
                reason = it->mid(prefix.size()).trimmed();
    }
    // From yakbd 0.10.0 that reason is also the report's one error (build.failed, cli.failed): say it, not "1 error(s)".
    int errors = m_report->errorCount();
    // A fill or export that fails says its first error (the picked file, a board layout to name, a fatal loss).
    if (!ok && (op == QLatin1String("fill") || op == QLatin1String("export")))
        for (const ReportEntry &e : m_report->entries())
            if (e.severity == QLatin1String("error") && !e.fromImport) {
                message = (op == QLatin1String("fill") ? tr("Nothing filled: %1") : tr("Not exported: %1")).arg(e.message);
                break;
            }
    if (!ok && message.isEmpty() && !reason.isEmpty() && (op == QLatin1String("fill") || op == QLatin1String("export")))
        message = (op == QLatin1String("fill") ? tr("Nothing filled: %1") : tr("Not exported: %1")).arg(reason);
    if (!ok && errors == 1 && (op == QLatin1String("compile") || op == QLatin1String("installer")))
        for (const ReportEntry &e : m_report->entries())
            if (e.severity == QLatin1String("error") && !e.fromImport
                && (e.kind == QLatin1String("build.failed") || e.kind == QLatin1String("cli.failed"))) {
                reason = e.message;
                errors = 0;
            }
    if (message.isEmpty()) {
        const int warnings = m_report->warningCount();
        if (op == QLatin1String("validate"))
            message = ok && warnings == 0 ? tr("No problems found")
                      : ok              ? tr("Valid, with %n warning(s)", nullptr, warnings)
                                        : tr("%n error(s), %1 warning(s)", nullptr, errors).arg(warnings);
        else if (op == QLatin1String("compile"))
            message = !ok && errors == 0 && !reason.isEmpty() ? tr("The build failed: %1").arg(reason)
                      : !ok      ? tr("The build failed: %n error(s)", nullptr, errors)
                      : windows ? tr("Built the layout DLLs")
                                : tr("Built the %1 layout in %2").arg(label, QDir::toNativeSeparators(m_outPath));
        else if (op == QLatin1String("installer"))
            message = !ok && errors == 0 && !reason.isEmpty() ? tr("The installer was not built: %1").arg(reason)
                      : !ok      ? tr("The installer was not built: %n error(s)", nullptr, errors)
                      : windows ? tr("Built the installer")
                                : tr("Built %1").arg(QDir::toNativeSeparators(m_outPath));
        else
            message = ok ? tr("Done") : tr("Failed: %n error(s)", nullptr, errors);
    }
    emit finished(op, ok, message);
}

} // namespace kbl
