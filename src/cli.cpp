#include "cli.h"

#include "appsettings.h"
#include "kbldocument.h"
#include "reportmodel.h"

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
    // This GUI speaks the 0.1 report format; later 0.x releases are expected to keep it (fields only added).
    if (m.captured(1).toInt() != 0 || m.captured(2).toInt() < 1) {
        if (problem)
            *problem = QCoreApplication::translate("Cli", "yakbd %1 is not supported; use 0.1 or a later 0.x release")
                           .arg(out.mid(6));
        return {};
    }
    if (problem)
        problem->clear();
    return out.mid(6);
}

// ---------------------------------------------------------------------------------------------------------------
// Targets. The editor knows the names and wording of the targets; which of them this CLI builds, which commands each
// has and what they write, it asks the CLI: `yakbd targets -json` (yakbd-cli docs/commands.md) when the CLI has it,
// else by the exit codes of docs/targets.md §1 (an unknown target, or a command the target does not have, is a usage
// error, exit 2, while a known one fails on the missing layout file, exit 1) and the -h of compile and installer.

namespace {
struct TargetWords {
    const char *name;
    const char *label;
    const char *filter; // the file type of the installer, or of a build that is one file, in the Save dialog
};
const TargetWords kTargets[] = {
    {"windows", QT_TRANSLATE_NOOP("Cli", "Windows"), QT_TRANSLATE_NOOP("Cli", "Windows programs")},
    {"macos", QT_TRANSLATE_NOOP("Cli", "macOS"), QT_TRANSLATE_NOOP("Cli", "Zip archives")},
    {"xkb", QT_TRANSLATE_NOOP("Cli", "Linux (XKB)"), QT_TRANSLATE_NOOP("Cli", "Archives")},
    {"android", QT_TRANSLATE_NOOP("Cli", "Android (physical)"), QT_TRANSLATE_NOOP("Cli", "Android apps")},
    {"androidime", QT_TRANSLATE_NOOP("Cli", "Android (on-screen)"), QT_TRANSLATE_NOOP("Cli", "Android apps")},
    {"ios", QT_TRANSLATE_NOOP("Cli", "iOS"), QT_TRANSLATE_NOOP("Cli", "Files")},
    {"chromeos", QT_TRANSLATE_NOOP("Cli", "ChromeOS"), QT_TRANSLATE_NOOP("Cli", "Zip archives")},
    {"keyman", QT_TRANSLATE_NOOP("Cli", "Keyman"), QT_TRANSLATE_NOOP("Cli", "Keyman packages")},
};
// The targets whose pin can derive a touch layout from the hardware layers (rule touchFromHardware), in the order
// the editor asks them.
const char *const kDeriveTargets[] = {"androidime", "ios"};
} // namespace

QString Cli::targetLabel(const QString &name) const
{
    for (const auto &t : kTargets)
        if (name == QLatin1String(t.name))
            return QCoreApplication::translate("Cli", t.label);
    return name;
}

static int runProbe(const QString &program, const QStringList &args, QString *output = nullptr)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    if (!p.waitForFinished(10000) || p.exitStatus() != QProcess::NormalExit) {
        p.kill();
        p.waitForFinished(1000);
        return -1;
    }
    if (output)
        *output = QString::fromUtf8(p.readAll());
    return p.exitCode();
}

void Cli::probeTargets()
{
    m_targets.clear();
    QVariantMap windows{{QStringLiteral("name"), QStringLiteral("windows")},
                        {QStringLiteral("label"), targetLabel(QStringLiteral("windows"))},
                        {QStringLiteral("pin"), true},
                        {QStringLiteral("installer"), true},
                        {QStringLiteral("installerSuffix"), QStringLiteral(".exe")},
                        {QStringLiteral("installerFilter"), QCoreApplication::translate("Cli", kTargets[0].filter)}};
    m_targets << windows;
    if (!available())
        return;
    bool listed = false;
    const QVariantList others = listedTargets(&listed);
    m_targets << (listed ? others : probedTargets());
}

// The entry of targets for one target, from what the CLI says it has.
static QVariantMap targetEntry(const TargetWords &t, const QString &label, bool pin, bool installer, const QString &installerSuffix,
                               const QString &compileKind, const QString &compileSuffix, const QString &runtime)
{
    const QString name = QLatin1String(t.name);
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
    info[QStringLiteral("runtime")] = runtime;
    // A build that is one file of the installer's type is its own installer (an Android APK): one command is enough.
    if (file && !compileSuffix.isEmpty() && compileSuffix == installerSuffix)
        info[QStringLiteral("installer")] = false;
    info[QStringLiteral("derive")] = false;
    for (const char *d : kDeriveTargets)
        if (name == QLatin1String(d))
            info[QStringLiteral("derive")] = pin;
    return info;
}

QVariantList Cli::listedTargets(bool *ok) const
{
    *ok = false;
    // `yakbd targets -json` (docs/commands.md of yakbd-cli): one run instead of the probes below. Older CLIs (the
    // pinned 0.2.0-preview.1) do not have it: exit code 2.
    QProcess p;
    p.start(m_program, {QStringLiteral("targets"), QStringLiteral("-json")});
    if (!p.waitForFinished(10000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        p.kill();
        p.waitForFinished(1000);
        return {};
    }
    const QJsonObject root = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    if (root.value(QStringLiteral("format")).toInt() != 1)
        return {};
    QHash<QString, QJsonObject> byName;
    for (const QJsonValue &v : root.value(QStringLiteral("targets")).toArray())
        byName.insert(v.toObject().value(QStringLiteral("name")).toString(), v.toObject());
    QVariantList out;
    for (const auto &t : kTargets) {
        const QString name = QLatin1String(t.name);
        if (name == QLatin1String("windows") || !byName.contains(name))
            continue;
        const QJsonObject cmds = byName.value(name).value(QStringLiteral("commands")).toObject();
        if (!cmds.contains(QStringLiteral("validate")))
            continue;
        const QJsonObject compile = cmds.value(QStringLiteral("compile")).toObject();
        const QJsonObject installer = cmds.value(QStringLiteral("installer")).toObject();
        out << targetEntry(t, targetLabel(name), cmds.contains(QStringLiteral("pin")), cmds.contains(QStringLiteral("installer")),
                           installer.value(QStringLiteral("suffix")).toString(), compile.value(QStringLiteral("output")).toString(),
                           compile.value(QStringLiteral("suffix")).toString(), compile.value(QStringLiteral("runtime")).toString());
    }
    *ok = true;
    return out;
}

QVariantList Cli::probedTargets() const
{
    QVariantList out;
    const QString none = QDir::temp().filePath(QStringLiteral("yakbd-gui-no-such-folder/none.kbl.json"));
    auto has = [&](const QString &command, const QString &name) {
        return runProbe(m_program, {command, QStringLiteral("-target"), name, QStringLiteral("-q"), none}) == 1;
    };
    // A CLI from before targets (0.1.0-preview.3) has no -target flag: Windows only, as before.
    if (!has(QStringLiteral("validate"), QStringLiteral("windows")))
        return out;
    for (const auto &t : kTargets) {
        const QString name = QLatin1String(t.name);
        if (name == QLatin1String("windows") || !has(QStringLiteral("validate"), name))
            continue;
        const bool pin = has(QStringLiteral("pin"), name);
        const bool installer = has(QStringLiteral("installer"), name);
        // The installer's file name suffix, from its -o flag's help ("output file (default <bundleName>.zip)").
        QString help, suffix;
        if (installer)
            runProbe(m_program, {QStringLiteral("installer"), QStringLiteral("-target"), name, QStringLiteral("-h")}, &help);
        static const QRegularExpression re(QStringLiteral("-o string\\s+[^\\n]*\\(default [^)\\s]*?((?:\\.[A-Za-z0-9]+)+)\\)"));
        if (const auto m = re.match(help); m.hasMatch())
            suffix = m.captured(1);
        // What compile writes and what it builds on, from its -o and -runtime flags: "output directory" or "output
        // folder" is a folder, anything else ("output file (default <name>.apk)") one file; a -runtime flag means the
        // target builds on a prebuilt runtime, a file or a folder as its help says.
        QString compileHelp;
        runProbe(m_program, {QStringLiteral("compile"), QStringLiteral("-target"), name, QStringLiteral("-h")}, &compileHelp);
        static const QRegularExpression outRe(QStringLiteral("\\n\\s*-o string\\s+([^\\n]*)"));
        const QString outHelp = outRe.match(compileHelp).captured(1);
        const bool folder = outHelp.isEmpty() || outHelp.contains(QLatin1String("directory")) || outHelp.contains(QLatin1String("folder"));
        // "output folder (default <name>)" is the folder the build becomes; "output directory: ... <dir>/<name>" a folder
        // the build goes into.
        const QString kind = !folder                                  ? QStringLiteral("file")
                             : outHelp.contains(QLatin1String("<dir>/")) ? QStringLiteral("dir")
                                                                         : QStringLiteral("folder");
        static const QRegularExpression defRe(QStringLiteral("\\(default [^)\\s]*?((?:\\.[A-Za-z0-9]+)+)\\)"));
        const QString compileSuffix = folder ? QString() : defRe.match(outHelp).captured(1);
        static const QRegularExpression rtRe(QStringLiteral("\\n\\s*-runtime string\\s+([^\\n]*)"));
        const auto rt = rtRe.match(compileHelp);
        const QString runtime = !rt.hasMatch() ? QString()
                                : rt.captured(1).contains(QLatin1String("folder")) ? QStringLiteral("folder")
                                                                                   : QStringLiteral("file");
        out << targetEntry(t, targetLabel(name), pin, installer, suffix, kind, compileSuffix, runtime);
    }
    return out;
}

QString Cli::target() const
{
    const QString want = m_settings ? m_settings->target() : m_pick;
    for (const QVariant &t : m_targets)
        if (t.toMap().value(QStringLiteral("name")).toString() == want)
            return want;
    return QStringLiteral("windows");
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

QString Cli::runtimeFor(const QString &name) const
{
    return m_settings ? m_settings->runtimeFor(name) : m_runtimes.value(name).toString();
}

void Cli::setRuntime(const QString &name, const QString &path)
{
    if (m_settings)
        m_settings->setRuntime(name, path);
    else if (path.isEmpty())
        m_runtimes.remove(name);
    else
        m_runtimes.insert(name, path);
}

QString Cli::deriveTarget() const
{
    for (const char *d : kDeriveTargets)
        for (const QVariant &t : m_targets)
            if (t.toMap().value(QStringLiteral("name")).toString() == QLatin1String(d) && t.toMap().value(QStringLiteral("derive")).toBool())
                return QLatin1String(d);
    return {};
}

QStringList Cli::targetArgs(const QString &command) const
{
    const QString t = target();
    // Windows keeps the command lines of the CLI before targets (they mean the same, docs/targets.md §1).
    if (t == QLatin1String("windows"))
        return command == QLatin1String("validate") ? QStringList{QStringLiteral("-windows")} : QStringList{};
    return {QStringLiteral("-target"), t};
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
    probeTargets();
    emit programChanged();
    emit targetChanged();
}

bool Cli::needsImport(const QString &path)
{
    const QString p = path.toLower();
    return p.endsWith(QLatin1String(".klc")) || p.endsWith(QLatin1String(".xml")) || p.endsWith(QLatin1String(".dll"));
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
                 QStringList{QStringLiteral("validate")} + targetArgs(QStringLiteral("validate"))
                     + QStringList{QStringLiteral("-report"), m_reportFile, m_docFile},
                 true);
}

bool Cli::importLayout(const QString &path)
{
    if (busy())
        return false;
    m_tmp = newTemp();
    m_importSource = QFileInfo(path).absoluteFilePath();
    m_docFile = m_tmp->filePath(QFileInfo(path).completeBaseName() + QStringLiteral(".kbl.json"));
    m_reportFile = m_tmp->filePath(QStringLiteral("report.json"));
    m_runTarget.clear();
    return start(QStringLiteral("import"),
                 {QStringLiteral("convert"), QStringLiteral("-report"), m_reportFile, m_importSource, m_docFile},
                 false);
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
                 QStringList{QStringLiteral("pin")} + targetArgs(QStringLiteral("pin"))
                     + QStringList{QStringLiteral("-report"), m_reportFile, m_docFile, m_pinOut},
                 true);
}

bool Cli::compile(const QString &outputFolder)
{
    if (!m_doc->loaded() || busy())
        return false;
    // A target built on a prebuilt runtime needs one (Preferences); without it the tool would refuse the command line.
    QStringList runtime;
    if (const QString kind = targetInfo().value(QStringLiteral("runtime")).toString(); !kind.isEmpty()) {
        const QString path = runtimeFor(target());
        if (path.isEmpty()) {
            emit finished(QStringLiteral("compile"), false,
                          tr("Building for %1 needs the YAKBD runtime it builds on: choose it in Preferences").arg(targetLabel(target())));
            return false;
        }
        runtime = {QStringLiteral("-runtime"), path};
    }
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
                 QStringList{QStringLiteral("compile")} + targetArgs(QStringLiteral("compile"))
                     + runtime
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
                 QStringList{QStringLiteral("installer")} + targetArgs(QStringLiteral("installer"))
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
    return start(QStringLiteral("derive"),
                 {QStringLiteral("pin"), QStringLiteral("-target"), from, QStringLiteral("-report"), m_reportFile, m_docFile, m_pinOut},
                 true);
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
        // Usage error: the GUI built a command line this CLI does not take.
        emit finished(op, false, tr("yakbd did not accept the command (exit 2); see Output"));
        return;
    }
    const bool ok = exitCode == 0;
    QString message;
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
    QFile rf(m_reportFile);
    if (rf.open(QIODevice::ReadOnly)) {
        const bool inDoc = op != QLatin1String("import");
        m_report->load(rf.readAll(), op, inDoc, QFileInfo(m_docFile).fileName());
    }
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
    // A command that fails without a report error says why on its last "yakbd <command>: " line (no kmc, no runtime).
    QString reason;
    if (!ok) {
        const QString prefix = QStringLiteral("yakbd %1: ").arg(op);
        const QStringList lines = output.split(QLatin1Char('\n'));
        for (auto it = lines.crbegin(); it != lines.crend() && reason.isEmpty(); ++it)
            if (it->startsWith(prefix))
                reason = it->mid(prefix.size()).trimmed();
    }
    if (message.isEmpty()) {
        const int errors = m_report->errorCount(), warnings = m_report->warningCount();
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
