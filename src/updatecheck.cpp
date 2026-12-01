#include "updatecheck.h"

#include "appsettings.h"
#include "cli.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

namespace kbl {

namespace {
// The CLI gives up after 3 seconds; this only ends a yakbd that hangs.
constexpr int kTimeoutMs = 15000;
constexpr qint64 kIntervalSecs = 24 * 60 * 60;

bool isRelease(const QString &v)
{
    static const QRegularExpression re(QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$"));
    return re.match(v).hasMatch();
}

QString firstLine(const QByteArray &bytes)
{
    const QString s = QString::fromUtf8(bytes).trimmed();
    return s.section(QLatin1Char('\n'), 0, 0).trimmed();
}
} // namespace

UpdateCheck::UpdateCheck(Cli *cli, AppSettings *settings, QObject *parent)
    : QObject(parent), m_cli(cli), m_settings(settings), m_timeout(new QTimer(this)),
      m_open([](const QUrl &url) { return QDesktopServices::openUrl(url); }),
      m_start([](const QString &program) { return QProcess::startDetached(program, {}); }),
      m_downloads(
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
          true
#else
          !qEnvironmentVariableIsEmpty("APPIMAGE") // an editor run as an AppImage; any other opens the release page
#endif
      )
{
    m_timeout->setSingleShot(true);
    m_timeout->setInterval(kTimeoutMs);
    connect(m_timeout, &QTimer::timeout, this, [this] {
        if (!m_proc)
            return;
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->deleteLater();
        Result r;
        r.current = version();
        r.error = tr("yakbd did not answer within %1 seconds").arg(kTimeoutMs / 1000);
        finish(r);
    });
}

UpdateCheck::~UpdateCheck()
{
    if (m_dlProc) {
        m_dlProc->disconnect(this);
        m_dlProc->kill();
        m_dlProc->waitForFinished(1000);
        if (!m_dl.part.isEmpty())
            QFile::remove(m_dl.part);
    }
    if (m_proc) {
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->waitForFinished(1000);
    }
}

QString UpdateCheck::version() const
{
    return m_version.isEmpty() && m_settings ? m_settings->version() : m_version;
}

UpdateCheck::Result UpdateCheck::parse(const QByteArray &out, const QByteArray &err, int exitCode, bool crashed)
{
    Result r;
    if (crashed) {
        r.error = tr("yakbd stopped before it answered");
        return r;
    }
    if (exitCode != 0) {
        // A yakbd before 0.4.0 has no `version -check` (a usage error, exit 2).
        const QString line = firstLine(err);
        r.error = line.isEmpty() ? tr("yakbd version -check ended with exit code %1").arg(exitCode)
                                 : tr("yakbd cannot check (%1)").arg(line);
        return r;
    }
    QJsonParseError pe;
    const QJsonObject o = QJsonDocument::fromJson(out.trimmed(), &pe).object();
    if (pe.error != QJsonParseError::NoError || o.isEmpty()) {
        r.error = tr("yakbd gave no answer the editor can read");
        return r;
    }
    r.current = o.value(QStringLiteral("current")).toString();
    if (o.contains(QStringLiteral("error"))) {
        r.error = o.value(QStringLiteral("error")).toString();
        return r;
    }
    r.latest = o.value(QStringLiteral("latest")).toString();
    if (o.value(QStringLiteral("product")).toString() != QLatin1String("editor") || !isRelease(r.latest)
        || !o.value(QStringLiteral("newer")).isBool()) {
        r.error = tr("yakbd gave no answer the editor can read");
        r.latest.clear();
        return r;
    }
    r.newer = o.value(QStringLiteral("newer")).toBool();
    r.ok = true;
    return r;
}

bool UpdateCheck::due(bool enabled, const QString &version, bool urlOverride, const QDateTime &last, const QDateTime &now)
{
    if (!enabled || (!isRelease(version) && !urlOverride))
        return false;
    if (!last.isValid())
        return true;
    const qint64 ago = last.secsTo(now);
    return ago >= kIntervalSecs || ago < 0;
}

QUrl UpdateCheck::releasePage(const QString &version)
{
    if (!isRelease(version))
        return {};
    return QUrl(QStringLiteral("https://github.com/yakbd/yakbd-gui/releases/tag/v") + version);
}

void UpdateCheck::checkIfDue()
{
    if (m_proc || !m_settings || m_dlProc || m_state == State::Downloaded)
        return;
    const bool urlOverride = !qEnvironmentVariableIsEmpty("YAKBD_UPDATE_URL");
    if (!due(m_settings->checkUpdates(), version(), urlOverride, m_settings->updateCheckedAt(),
             QDateTime::currentDateTimeUtc())) {
        // Not due: what the last check found still holds for this version.
        const QVariantMap found = m_settings->updateFound();
        if (m_settings->checkUpdates() && found.value(QStringLiteral("current")).toString() == version()
            && found.value(QStringLiteral("newer")).toBool()
            && found.value(QStringLiteral("latest")).toString() != m_settings->updateDismissed()
            && isRelease(found.value(QStringLiteral("latest")).toString())) {
            m_result = Result{true, true, version(), found.value(QStringLiteral("latest")).toString(), {}};
            setState(State::Newer);
        }
        return;
    }
    if (!m_cli || !m_cli->available())
        return; // silent: the editor shows the missing yakbd elsewhere
    start(false);
}

void UpdateCheck::checkNow()
{
    if (m_dlProc || m_state == State::Downloaded)
        return; // the bar shows the download (Cancel, Install now); a check would replace it
    m_explicit = true;
    if (m_proc) {
        setState(State::Checking);
        return;
    }
    if (!m_cli || !m_cli->available()) {
        Result r;
        r.current = version();
        r.error = m_cli && !m_cli->problem().isEmpty() ? m_cli->problem() : tr("yakbd was not found");
        finish(r);
        return;
    }
    start(true);
}

void UpdateCheck::start(bool explicitCheck)
{
    m_explicit = explicitCheck;
    // The time is kept before the request, as yakbd does: without network the editor tries once a day.
    if (m_settings)
        m_settings->setUpdateCheckedAt(QDateTime::currentDateTimeUtc());
    auto *p = new QProcess(this);
    m_proc = p;
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        m_timeout->stop();
        const Result r = parse(p->readAllStandardOutput(), p->readAllStandardError(), code,
                               status != QProcess::NormalExit);
        p->deleteLater();
        finish(r);
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return; // the rest end in finished()
        m_timeout->stop();
        p->deleteLater();
        Result r;
        r.current = version();
        r.error = tr("yakbd could not be started");
        finish(r);
    });
    if (explicitCheck)
        setState(State::Checking);
    m_timeout->start();
    p->start(m_cli->program(), {QStringLiteral("version"), QStringLiteral("-check"), QStringLiteral("-json"),
                                QStringLiteral("-product"), QStringLiteral("editor"), QStringLiteral("-current"),
                                version()});
}

void UpdateCheck::finish(const Result &r)
{
    m_proc = nullptr;
    m_result = r;
    if (m_result.current.isEmpty())
        m_result.current = version();
    if (r.ok && m_settings)
        m_settings->setUpdateFound({{QStringLiteral("current"), m_result.current},
                                    {QStringLiteral("latest"), r.latest},
                                    {QStringLiteral("newer"), r.newer}});
    const bool explicitCheck = m_explicit;
    m_explicit = false;
    if (r.ok && r.newer && (explicitCheck || !m_settings || r.latest != m_settings->updateDismissed()))
        setState(State::Newer);
    else if (explicitCheck)
        setState(r.ok ? State::UpToDate : State::Failed);
    else
        setState(State::Idle);
}

QString UpdateCheck::downloadFolder() const
{
    if (!m_folder.isEmpty())
        return m_folder;
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    return dir;
}

void UpdateCheck::download()
{
    if (m_state != State::Newer || m_dlProc)
        return;
    if (!m_downloads) {
        openReleasePage();
        return;
    }
    if (!m_cli || !m_cli->available()) {
        failDownload(m_cli && !m_cli->problem().isEmpty() ? m_cli->problem() : tr("yakbd was not found"));
        return;
    }
    const QString dir = downloadFolder();
    QDir().mkpath(dir);
    m_dl = Download{};
    m_dlBuffer.clear();
    m_dlLast.clear();
    auto *p = new QProcess(this);
    m_dlProc = p;
    connect(p, &QProcess::readyReadStandardOutput, this, [this, p] {
        m_dlBuffer += p->readAllStandardOutput();
        for (qsizetype nl; (nl = m_dlBuffer.indexOf('\n')) >= 0;) {
            const QByteArray line = m_dlBuffer.left(nl).trimmed();
            m_dlBuffer.remove(0, nl + 1);
            if (!line.isEmpty())
                readLine(line);
        }
    });
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        m_dlBuffer += p->readAllStandardOutput();
        for (const QByteArray &line : m_dlBuffer.split('\n'))
            if (!line.trimmed().isEmpty())
                readLine(line.trimmed());
        m_dlBuffer.clear();
        const QByteArray err = p->readAllStandardError();
        p->deleteLater();
        m_dlProc = nullptr;
        downloadFinished(code, status != QProcess::NormalExit, err);
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        p->deleteLater();
        m_dlProc = nullptr;
        failDownload(tr("yakbd could not be started"));
    });
    setState(State::Downloading);
    p->start(m_cli->program(), {QStringLiteral("version"), QStringLiteral("-check"), QStringLiteral("-json"),
                                QStringLiteral("-product"), QStringLiteral("editor"), QStringLiteral("-current"),
                                version(), QStringLiteral("-download"), QDir::toNativeSeparators(dir)});
}

bool UpdateCheck::readLine(const QByteArray &line)
{
    QJsonParseError pe;
    const QJsonObject o = QJsonDocument::fromJson(line, &pe).object();
    if (pe.error != QJsonParseError::NoError || o.isEmpty())
        return false;
    const QString event = o.value(QStringLiteral("event")).toString();
    if (event == QLatin1String("download")) {
        m_dl.part = o.value(QStringLiteral("part")).toString();
        m_dl.size = o.value(QStringLiteral("size")).toInteger();
        emit progressChanged();
    } else if (event == QLatin1String("progress")) {
        m_dl.received = o.value(QStringLiteral("received")).toInteger();
        m_dl.size = o.value(QStringLiteral("size")).toInteger(m_dl.size);
        emit progressChanged();
    } else if (event.isEmpty()) {
        m_dlLast = line; // the answer: the check's object with file and kind, or error
    }
    return true; // other events: later additions, ignored
}

void UpdateCheck::downloadFinished(int exitCode, bool crashed, const QByteArray &err)
{
    const QJsonObject o = QJsonDocument::fromJson(m_dlLast).object();
    const QString file = o.value(QStringLiteral("file")).toString();
    const QString kind = o.value(QStringLiteral("kind")).toString();
    if (!crashed && exitCode == 0 && !file.isEmpty() && !kind.isEmpty()) {
        m_dl.file = file;
        m_dl.kind = kind;
        m_dl.part.clear();
        setState(State::Downloaded);
        return;
    }
    if (!crashed && exitCode == 0 && o.contains(QStringLiteral("newer")) && !o.value(QStringLiteral("newer")).toBool()) {
        failDownload(tr("yakbd found no newer version to download"));
        return;
    }
    QString why = o.value(QStringLiteral("error")).toString();
    if (why.isEmpty()) {
        const QString line = firstLine(err);
        // A yakbd before 0.6.0 has no -download (a usage error, exit 2).
        why = crashed           ? tr("yakbd stopped before it answered")
              : line.isEmpty() ? tr("yakbd ended with exit code %1").arg(exitCode)
                               : tr("yakbd cannot download (%1)").arg(line);
    }
    failDownload(why);
}

void UpdateCheck::failDownload(const QString &why)
{
    if (!m_dl.part.isEmpty())
        QFile::remove(m_dl.part);
    m_dl = Download{};
    m_result.error = why;
    setState(State::DownloadFailed);
}

void UpdateCheck::cancelDownload()
{
    if (!m_dlProc)
        return;
    QProcess *p = m_dlProc;
    p->disconnect(this);
    p->kill();
    p->waitForFinished(3000);
    p->deleteLater();
    m_dlProc = nullptr;
    if (!m_dl.part.isEmpty())
        QFile::remove(m_dl.part); // yakbd deletes it itself only when it can finish
    m_dl = Download{};
    setState(State::Newer);
}

void UpdateCheck::install()
{
    if (m_state == State::Downloaded)
        emit installRequested();
}

bool UpdateCheck::launch()
{
    if (m_state != State::Downloaded || m_dl.file.isEmpty())
        return false;
    bool ok = false;
    if (m_dl.kind == QLatin1String("appimage"))
        ok = m_start && m_start(m_dl.file);
    else if (m_dl.kind == QLatin1String("setup") || m_dl.kind == QLatin1String("dmg"))
        ok = m_open && m_open(QUrl::fromLocalFile(m_dl.file));
    if (!ok) {
        const QString file = m_dl.file;
        m_dl = Download{};
        m_result.error = tr("%1 could not be started").arg(QDir::toNativeSeparators(file));
        setState(State::DownloadFailed);
    }
    return ok;
}

void UpdateCheck::showInFolder()
{
    if (m_state == State::Downloaded && m_open)
        m_open(QUrl::fromLocalFile(QFileInfo(m_dl.file).absolutePath()));
}

void UpdateCheck::openReleasePage()
{
    const QUrl page = releasePage(m_result.latest);
    if (page.isValid() && m_open)
        m_open(page);
}

void UpdateCheck::dismiss()
{
    if (m_state == State::Downloading)
        return; // Cancel first
    if (m_state == State::Newer && m_settings)
        m_settings->setUpdateDismissed(m_result.latest);
    setState(State::Idle);
}

void UpdateCheck::setState(State s)
{
    m_state = s;
    emit stateChanged();
}

bool UpdateCheck::waitForFinished(int msecs)
{
    QDeadlineTimer deadline(msecs);
    while ((m_proc || m_dlProc) && !deadline.hasExpired())
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    return !m_proc && !m_dlProc;
}

} // namespace kbl
