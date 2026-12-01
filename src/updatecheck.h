// Tells whether a newer editor release exists, and downloads it when the person asks. The editor uses no network
// itself: it asks the yakbd it runs, `yakbd version -check -json -product editor -current <editor version>`
// (yakbd-cli docs/commands.md, `version`), in a process of its own, so a check never waits for or blocks a
// validation. Automatic checks (on start) run at most once in 24 hours, only when Preferences › "Check for updates
// automatically" is on and the editor is a release (0.4.0, not 0.4.0-dev or 0.4.0-rehearsal.1) or YAKBD_UPDATE_URL is
// set; Help › Check for Updates… always checks. "Download and install" runs the same command with `-download
// <Downloads folder>` (yakbd checks the file against the release's release.json and says what kind of file it is),
// shows its progress with Cancel, then offers Install now (Windows' setup, macOS' disk image: opened as the file
// manager would open it, then the editor closes) or Start the new version (a Linux AppImage), Show in folder, and on
// failure Open release page (yakbd-cli docs/updates.md, "Downloading an update"). On Linux only an editor run as an
// AppImage downloads; any other opens the release page.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QUrl>
#include <functional>

class QTimer;

namespace kbl {

class AppSettings;
class Cli;

class UpdateCheck : public QObject
{
    Q_OBJECT

public:
    // Idle: nothing to show. Checking: an explicit check runs. Newer: a newer release (the bar offers Download and
    // install). UpToDate, Failed: the answer to an explicit check (automatic checks show only Newer). Downloading,
    // Downloaded, DownloadFailed: "Download and install" and its outcome.
    enum class State { Idle, Checking, Newer, UpToDate, Failed, Downloading, Downloaded, DownloadFailed };
    Q_ENUM(State)

    struct Result {
        bool ok = false;    // the CLI answered with a usable result
        bool newer = false; // latest is above current
        QString current, latest, error;
    };

    UpdateCheck(Cli *cli, AppSettings *settings, QObject *parent = nullptr);
    ~UpdateCheck() override;

    // What `yakbd version -check -json ...` printed and how it ended; never throws, an unusable answer is an error.
    static Result parse(const QByteArray &out, const QByteArray &err, int exitCode, bool crashed);
    // Whether an automatic check is due: the setting is on, the version is a release (or YAKBD_UPDATE_URL is set)
    // and the last check is 24 hours ago or more (or in the future: the clock was set back).
    static bool due(bool enabled, const QString &version, bool urlOverride, const QDateTime &last, const QDateTime &now);
    // The release page of an editor version (major.minor.patch), built from the constant repository; empty otherwise.
    static QUrl releasePage(const QString &version);

    // On start: checks when due; otherwise shows the newer release the last check found, unless it was dismissed.
    void checkIfDue();
    // Help › Check for Updates…: checks now and shows the answer, whatever it is.
    void checkNow();
    // Download and install: downloads the newer version into the Downloads folder (or, where the editor does not
    // download, opens the release page in the browser).
    void download();
    // Cancel while downloading: stops yakbd and deletes its partial file; the bar offers the newer version again.
    void cancelDownload();
    // Install now / Start the new version: asks the window to close (installRequested); the window calls launch().
    void install();
    // Opens the downloaded file as the file manager would (setup, disk image) or starts it (AppImage); false when it
    // could not, then the bar says why.
    bool launch();
    // Show in folder: opens the folder of the downloaded file.
    void showInFolder();
    // Open release page (after a failed download).
    void openReleasePage();

    // What the download has: its partial file, the downloaded file and its kind (setup, dmg, appimage, archive),
    // bytes received and expected.
    struct Download {
        QString part, file, kind;
        qint64 received = 0, size = 0;
    };
    Download downloadInfo() const { return m_dl; }
    // Whether Download and install downloads here (Windows, macOS, a Linux AppImage), else it opens the release page.
    bool downloads() const { return m_downloads; }
    void setDownloads(bool on) { m_downloads = on; }
    // The folder downloads go to (the Downloads folder; tests set another).
    QString downloadFolder() const;
    void setDownloadFolder(const QString &dir) { m_folder = dir; }
    // Starts a program detached (QProcess::startDetached; tests record it instead).
    void setStarter(std::function<bool(const QString &)> start) { m_start = std::move(start); }
    // The download's output, one JSON line of `version -check -json -download`; false when the line is not one.
    bool readLine(const QByteArray &line);
    // Dismiss: hides the bar; a dismissed newer version is not shown again by automatic checks.
    void dismiss();

    State state() const { return m_state; }
    Result result() const { return m_result; }
    bool running() const { return bool(m_proc); }
    // The editor version compared (AppSettings::version(); tests set another).
    QString version() const;
    void setVersion(const QString &v) { m_version = v; }
    // The function that opens a page (QDesktopServices::openUrl; tests record the URL instead).
    void setOpener(std::function<bool(const QUrl &)> open) { m_open = std::move(open); }
    // For tests: wait until the running check ends.
    bool waitForFinished(int msecs = 20000);

signals:
    void stateChanged();
    void progressChanged();
    // Install now: the window offers to save, then calls launch() and closes when it returns true.
    void installRequested();

private:
    void start(bool explicitCheck);
    void downloadFinished(int exitCode, bool crashed, const QByteArray &err);
    void failDownload(const QString &why);
    void finish(const Result &r);
    void setState(State s);

    Cli *m_cli;
    AppSettings *m_settings;
    State m_state = State::Idle;
    Result m_result;
    bool m_explicit = false;
    QString m_version;
    QPointer<QProcess> m_proc;
    QTimer *m_timeout;
    std::function<bool(const QUrl &)> m_open;
    std::function<bool(const QString &)> m_start;
    QPointer<QProcess> m_dlProc;
    Download m_dl;
    QByteArray m_dlBuffer, m_dlLast;
    QString m_folder;
    bool m_downloads = true;
};

} // namespace kbl
