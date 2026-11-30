// Tells whether a newer editor release exists. The editor uses no network itself: it asks the yakbd it runs,
// `yakbd version -check -json -product editor -current <editor version>` (yakbd-cli docs/commands.md, `version`), in
// a process of its own, so a check never waits for or blocks a validation. Automatic checks (on start) run at most
// once in 24 hours, only when Preferences › "Check for updates automatically" is on and the editor is a release
// (0.4.0, not 0.4.0-dev or 0.4.0-rehearsal.1) or YAKBD_UPDATE_URL is set; Help › Check for Updates… always checks.
// Nothing is downloaded or installed: Download opens the release page in the browser.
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
    // Idle: nothing to show. Checking: an explicit check runs. Newer: a newer release (the bar offers Download).
    // UpToDate, Failed: the answer to an explicit check (automatic checks show only Newer).
    enum class State { Idle, Checking, Newer, UpToDate, Failed };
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
    // Download: opens the release page of the newer version in the browser.
    void download();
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

private:
    void start(bool explicitCheck);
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
};

} // namespace kbl
