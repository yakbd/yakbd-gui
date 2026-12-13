// Runs the yakbd command-line tool. The GUI never builds or converts layouts itself: it writes the open
// document to a temporary file and asks the CLI, then reads the CLI's JSON report.
#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTemporaryDir>
#include <QVariant>
#include <memory>

namespace kbl {

class KblDocument;
class ReportModel;
class AppSettings;

class Cli : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString program READ program NOTIFY programChanged)
    Q_PROPERTY(QString version READ version NOTIFY programChanged)
    Q_PROPERTY(bool available READ available NOTIFY programChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY programChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString operation READ operation NOTIFY busyChanged)
    Q_PROPERTY(QString log READ log NOTIFY logChanged)
    // The targets this CLI builds for, Windows first: [{name, label, pin, installer, installerSuffix, installerFilter,
    // compileOutput ("folder" or "file"), compileSuffix, compileFilter, derive}].
    Q_PROPERTY(QVariantList targets READ targets NOTIFY programChanged)
    // The picked target (AppSettings.target when this CLI has it, else windows) and its entry of targets.
    Q_PROPERTY(QString target READ target NOTIFY targetChanged)
    Q_PROPERTY(QVariantMap targetInfo READ targetInfo NOTIFY targetChanged)
    // The target of the last finished command (the report in the Problems panel).
    Q_PROPERTY(QString reportTarget READ reportTarget NOTIFY reportTargetChanged)

public:
    Cli(KblDocument *doc, ReportModel *report, AppSettings *settings, QObject *parent = nullptr);

    QString program() const { return m_program; }
    QString version() const { return m_version; }
    bool available() const { return !m_program.isEmpty() && !m_version.isEmpty(); }
    QString problem() const { return m_problem; }
    bool busy() const { return bool(m_proc); }
    QString operation() const { return m_op; }
    QString log() const { return m_log; }
    QVariantList targets() const { return m_targets; }
    QString target() const;
    QVariantMap targetInfo() const;
    QString reportTarget() const { return m_reportTarget; }
    // Picks the target (into AppSettings.target when the Cli has settings).
    Q_INVOKABLE void setTarget(const QString &name);
    Q_INVOKABLE QString targetLabel(const QString &name) const;
    // The target whose `pin` derives a touch layout from the hardware layers (rule touchFromHardware), "" for none.
    Q_PROPERTY(QString deriveTarget READ deriveTarget NOTIFY programChanged)
    QString deriveTarget() const;

    // Finds yakbd: $YAKBD_CLI, the configured path, ..\CLI\ (the Windows install layout), beside the editor, PATH.
    Q_INVOKABLE void locate();
    static QString findProgram(const QString &configured);
    static QString queryVersion(const QString &program, QString *problem);

    Q_INVOKABLE bool validate();
    // langIdAuto: `-langid auto` (DLL input on Windows: the CLI picks among the registry's languages for the DLL).
    // extra: flags before the input (a QMK keymap's -board, -board-layout and -host).
    Q_INVOKABLE bool importLayout(const QString &path, bool langIdAuto = false, const QStringList &extra = {});
    // Whether the last import ran with `-langid auto`.
    bool importedWithLangIdAuto() const { return m_importAuto; }
    Q_INVOKABLE bool pinDefaults();
    Q_INVOKABLE bool compile(const QString &outputFolder);
    Q_INVOKABLE bool buildInstaller(const QString &outputFile);
    // Asks `pin` of deriveTarget for the touch layout it derives from the hardware layers and adds only that (the
    // touch sets and their keys) to the document, as one undo step.
    Q_INVOKABLE bool deriveTouch();
    // Writes the layout in another file format with `yakbd convert -to <format>` (exportFormats()).
    Q_INVOKABLE bool exportLayout(const QString &format, const QString &outputFile);
    // Fills part of the file from a file the person picks, with `yakbd pin`: what "board" takes targets.qmk's
    // layout, keys (position and matrix place) and USB ids from a QMK info.json (-board), "host" targets.hostLayout
    // from the host's layout file (-host); the positions the board adds come along, as one undo step (op "fill").
    // A board's layoutMacro and keyboard (when not empty) go to the tool as -board-layout and -keyboard; the keyboard
    // name then comes back too.
    Q_INVOKABLE bool fill(const QString &what, const QString &file, const QString &layoutMacro = {}, const QString &keyboard = {});
    // Whether this CLI lists the target (qmk: format 0.8, its keymap.json, VIA, Vial, .dof and akl.gg files).
    Q_INVOKABLE bool hasTarget(const QString &name) const;
    // The formats exportLayout writes: [{format, label, suffix, filter}].
    static QVariantList exportFormats();
    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void cancel();

    // Formats the CLI can read and what the GUI opens through `convert`.
    Q_INVOKABLE static bool needsImport(const QString &path);
    // A QMK keymap.json (by its name, as the CLI tells it: keymap.json, <name>.keymap.json): its import needs a board.
    static bool isQmkKeymap(const QString &path);

    // For tests: wait until the running command ends.
    bool waitForFinished(int msecs = 60000);
    // The entries of targets after Windows, from `yakbd targets -json` (none when the CLI does not answer it).
    QVariantList listedTargets() const;

signals:
    void programChanged();
    void busyChanged();
    void logChanged();
    void targetChanged();
    void reportTargetChanged();
    // op: validate, import, pin, derive, compile, installer, export, fill. ok: exit code 0. message: one line for the status bar.
    void finished(const QString &op, bool ok, const QString &message);
    void imported(const QString &sourcePath);

private:
    bool start(const QString &op, const QStringList &args, bool writeDocument);
    void onFinished(int exitCode, QProcess::ExitStatus status);
    void appendLog(const QString &text);
    void loadTargets();
    // The arguments that pick the current target for a command.
    QStringList targetArgs() const;

    KblDocument *m_doc;
    ReportModel *m_report;
    AppSettings *m_settings;
    QString m_program;
    QString m_version;
    QString m_problem;
    QString m_op;
    QString m_log;
    QString m_importSource;
    bool m_importAuto = false;
    QString m_pinOut;
    QString m_fill;       // "board" or "host" while a fill runs
    QString m_fillSource; // the file a fill reads
    bool m_fillKeyboard = false; // the fill was given the keyboard name
    QVariantList m_targets;
    QString m_runTarget;
    QString m_reportTarget;
    QString m_pick = QStringLiteral("windows"); // the pick without AppSettings (tests)
    QString m_outPath;
    QPointer<QProcess> m_proc;
    std::unique_ptr<QTemporaryDir> m_tmp;
    QString m_docFile;
    QString m_reportFile;
};

} // namespace kbl
