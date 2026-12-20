// The update check (src/updatecheck.*) and its bar: what the editor makes of the CLI's `version -check -json`
// answers, when an automatic check is due, the cache and the dismissed version, Help › Check for Updates…, Download
// and Dismiss, the Preferences switch. A fake yakbd (this program, started with "version ...") gives canned answers on
// every OS; with the real yakbd (YAKBD_CLI) and a release.json served on 127.0.0.1 (YAKBD_UPDATE_URL) the same
// path runs end to end where Qt Network is built in (not on Windows: the guest serves the file with PowerShell).
// YAKBD_SHOTS=<folder> saves the bar in light and dark.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/asker.h"
#include "ui/mainwindow.h"
#include "ui/settingswindow.h"
#include "updatecheck.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QTest>
#include <QThread>
#include <QSignalSpy>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef YAKBD_TEST_SERVER
#include <QTcpServer>
#include <QTcpSocket>
#endif

using namespace kbl;

namespace {

// The fake yakbd's answer to `version -check ...` (stdout, stderr, exit code); its plain `version` says 0.4.0.
void fakeAnswer(const QByteArray &out, const QByteArray &err = {}, int exitCode = 0)
{
    qputenv("YAKBD_FAKE_OUT", out);
    qputenv("YAKBD_FAKE_ERR", err);
    qputenv("YAKBD_FAKE_EXIT", QByteArray::number(exitCode));
}

QByteArray answer(const char *current, const char *latest, bool newer)
{
    return QStringLiteral("{\"product\":\"editor\",\"current\":\"%1\",\"latest\":\"%2\",\"page\":"
                          "\"https://github.com/yakbd/yakbd-gui/releases/tag/v%2\",\"newer\":%3}")
        .arg(QLatin1String(current), QLatin1String(latest), newer ? QStringLiteral("true") : QStringLiteral("false"))
        .toUtf8();
}

#ifdef YAKBD_TEST_SERVER
// Serves one body to every request on 127.0.0.1 (HTTP/1.0, then closes), as GitHub's release download would.
class ReleaseServer : public QTcpServer
{
public:
    QByteArray body;
    QMap<QByteArray, QByteArray> files; // by request path, instead of body
    int requests = 0;
    QByteArray lastRequest;

    explicit ReleaseServer(QObject *parent = nullptr) : QTcpServer(parent)
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, s, [this, s] {
                    const QByteArray req = s->property("request").toByteArray() + s->readAll();
                    s->setProperty("request", req);
                    if (!req.contains("\r\n\r\n"))
                        return;
                    lastRequest = req;
                    ++requests;
                    const QByteArray path = req.split(' ').value(1);
                    const QByteArray b = files.contains(path) ? files.value(path) : body;
                    s->write("HTTP/1.0 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                             + QByteArray::number(b.size()) + "\r\n\r\n" + b);
                    s->disconnectFromHost();
                });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QByteArray url() const { return "http://127.0.0.1:" + QByteArray::number(serverPort()) + "/release.json"; }
};
#endif

// Answers "Do you want to save the changes?" with next, and counts the questions.
class ScriptedAsker : public Asker
{
public:
    Unsaved next = Unsaved::Cancel;
    int asked = 0;
    void unsaved(QWidget *, const QString &, std::function<void(Unsaved)> done) override
    {
        ++asked;
        done(next);
    }
    void openFile(QWidget *, const QString &, const QString &, const QStringList &, PathDone done) override { done({}); }
    void saveFile(QWidget *, const QString &, const QString &, const QStringList &, const QString &, PathDone done) override
    {
        done({});
    }
    void folder(QWidget *, const QString &, const QString &, PathDone done) override { done({}); }
    void error(QWidget *, const QString &) override {}
};

} // namespace

class TestUpdates : public QObject
{
    Q_OBJECT

    QByteArray realCli;
    QTemporaryDir tmp;

    // A Cli on the fake yakbd (this program).
    struct Fake {
        AppSettings settings;
        KblDocument doc;
        ReportModel report;
        Cli cli{&doc, &report, &settings};
        UpdateCheck check{&cli, &settings};
        QList<QUrl> opened;
        Fake()
        {
            settings.setCliPath(QCoreApplication::applicationFilePath());
            check.setVersion(QStringLiteral("0.4.0"));
            check.setDownloads(false); // Download opens the release page; the download tests switch it on
            check.setOpener([this](const QUrl &u) {
                opened << u;
                return true;
            });
        }
    };

private slots:
    void initTestCase()
    {
        AppSettings::setPersistent(false);
        realCli = qgetenv("YAKBD_CLI");
        qunsetenv("YAKBD_CLI"); // Cli::findProgram prefers it over the configured path
        qunsetenv("YAKBD_UPDATE_URL");
        QVERIFY(tmp.isValid());
        qputenv("YAKBD_FAKE_ARGS", QDir(tmp.path()).filePath(QStringLiteral("args.txt")).toLocal8Bit());
    }

    void parse_data()
    {
        QTest::addColumn<QByteArray>("out");
        QTest::addColumn<QByteArray>("err");
        QTest::addColumn<int>("exitCode");
        QTest::addColumn<bool>("ok");
        QTest::addColumn<bool>("newer");
        QTest::addColumn<QString>("latest");
        QTest::addColumn<QString>("error");
        QTest::newRow("newer") << answer("0.4.0", "0.4.1", true) << QByteArray() << 0 << true << true << "0.4.1" << "";
        QTest::newRow("same") << answer("0.4.0", "0.4.0", false) << QByteArray() << 0 << true << false << "0.4.0" << "";
        QTest::newRow("older") << answer("0.5.0", "0.4.0", false) << QByteArray() << 0 << true << false << "0.4.0" << "";
        QTest::newRow("offline")
            << QByteArray("{\"product\":\"editor\",\"current\":\"0.4.0\",\"newer\":false,\"error\":\"fetching the editor's "
                          "release.json: timeout after 3s\"}\n")
            << QByteArray("fetching the editor's release.json: timeout after 3s\n") << 0 << false << false << ""
            << "fetching the editor's release.json: timeout after 3s";
        QTest::newRow("yakbd before 0.4.0") << QByteArray() << QByteArray("flag provided but not defined: -check\nUsage: ...\n")
                                            << 2 << false << false << ""
                                            << "yakbd cannot check (flag provided but not defined: -check)";
        QTest::newRow("exit code only") << QByteArray() << QByteArray() << 1 << false << false << ""
                                        << "yakbd version -check ended with exit code 1";
        QTest::newRow("not JSON") << QByteArray("yakbd 0.4.1 is available\n") << QByteArray() << 0 << false << false << ""
                                  << "yakbd gave no answer the editor can read";
        QTest::newRow("another product") << answer("0.4.0", "0.4.1", true).replace("editor", "yakbd") << QByteArray() << 0
                                         << false << false << "" << "yakbd gave no answer the editor can read";
        QTest::newRow("pre-release latest") << answer("0.4.0", "0.4.1-rehearsal.1", true) << QByteArray() << 0 << false
                                            << false << "" << "yakbd gave no answer the editor can read";
    }

    void parse()
    {
        QFETCH(QByteArray, out);
        QFETCH(QByteArray, err);
        QFETCH(int, exitCode);
        QFETCH(bool, ok);
        QFETCH(bool, newer);
        QFETCH(QString, latest);
        QFETCH(QString, error);
        const UpdateCheck::Result r = UpdateCheck::parse(out, err, exitCode, false);
        QCOMPARE(r.ok, ok);
        QCOMPARE(r.newer, newer);
        QCOMPARE(r.latest, latest);
        QCOMPARE(r.error, error);
        QVERIFY(!UpdateCheck::parse(answer("0.4.0", "0.4.1", true), {}, 0, true).ok); // crashed
    }

    void due()
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        QVERIFY(UpdateCheck::due(true, QStringLiteral("0.4.0"), false, {}, now));
        QVERIFY(!UpdateCheck::due(false, QStringLiteral("0.4.0"), false, {}, now));                      // switched off
        QVERIFY(!UpdateCheck::due(true, QStringLiteral("0.4.0-dev"), false, {}, now));                   // development
        QVERIFY(!UpdateCheck::due(true, QStringLiteral("0.4.0-rehearsal.1"), false, {}, now));           // rehearsal
        QVERIFY(UpdateCheck::due(true, QStringLiteral("0.4.0-rehearsal.1"), true, {}, now));             // YAKBD_UPDATE_URL
        QVERIFY(!UpdateCheck::due(true, QStringLiteral("0.4.0"), true, now.addSecs(-23 * 3600), now));  // today
        QVERIFY(UpdateCheck::due(true, QStringLiteral("0.4.0"), false, now.addSecs(-24 * 3600), now));  // a day ago
        QVERIFY(UpdateCheck::due(true, QStringLiteral("0.4.0"), false, now.addSecs(3600), now));         // clock set back
    }

    void releasePage()
    {
        QCOMPARE(UpdateCheck::releasePage(QStringLiteral("0.4.1")),
                 QUrl(QStringLiteral("https://github.com/yakbd/yakbd-gui/releases/tag/v0.4.1")));
        QVERIFY(UpdateCheck::releasePage(QStringLiteral("0.4.1/../../evil")).isEmpty());
        QVERIFY(UpdateCheck::releasePage(QString()).isEmpty());
    }

    // The automatic check: due → asks the CLI with the editor's version; a newer version shows; Dismiss keeps it
    // away from later automatic checks, not from an explicit one.
    void automaticAndDismiss()
    {
        Fake f;
        QVERIFY2(f.cli.available(), qPrintable(f.cli.problem()));
        fakeAnswer(answer("0.4.0", "0.4.1", true));
        f.check.checkIfDue();
        QVERIFY(f.check.running());
        QCOMPARE(f.check.state(), UpdateCheck::State::Idle); // automatic: nothing shows while it runs
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Newer);
        QCOMPARE(f.check.result().latest, QStringLiteral("0.4.1"));
        QFile args(qEnvironmentVariable("YAKBD_FAKE_ARGS"));
        QVERIFY(args.open(QIODevice::ReadOnly));
        QCOMPARE(args.readAll().trimmed(), QByteArray("version -check -json -product editor -current 0.4.0"));
        QVERIFY(f.settings.updateCheckedAt().isValid());
        QCOMPARE(f.settings.updateFound().value(QStringLiteral("latest")).toString(), QStringLiteral("0.4.1"));

        f.check.download();
        QCOMPARE(f.opened, (QList<QUrl>{QUrl(QStringLiteral("https://github.com/yakbd/yakbd-gui/releases/tag/v0.4.1"))}));
        f.check.dismiss();
        QCOMPARE(f.check.state(), UpdateCheck::State::Idle);
        QCOMPARE(f.settings.updateDismissed(), QStringLiteral("0.4.1"));

        // Not due again today: the cache answers, and 0.4.1 was dismissed.
        f.check.checkIfDue();
        QVERIFY(!f.check.running());
        QCOMPARE(f.check.state(), UpdateCheck::State::Idle);
        // A due check that finds the dismissed version stays quiet too.
        f.settings.setUpdateCheckedAt({});
        f.check.checkIfDue();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Idle);
        // Help › Check for Updates… shows it anyway.
        f.check.checkNow();
        QCOMPARE(f.check.state(), UpdateCheck::State::Checking);
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Newer);
    }

    // Not due today, not dismissed: the version the last check found shows without asking again.
    void cachedNewerShows()
    {
        Fake f;
        f.settings.setUpdateCheckedAt(QDateTime::currentDateTimeUtc());
        f.settings.setUpdateFound({{QStringLiteral("current"), QStringLiteral("0.4.0")},
                                   {QStringLiteral("latest"), QStringLiteral("0.4.2")},
                                   {QStringLiteral("newer"), true}});
        f.check.checkIfDue();
        QVERIFY(!f.check.running());
        QCOMPARE(f.check.state(), UpdateCheck::State::Newer);
        QCOMPARE(f.check.result().latest, QStringLiteral("0.4.2"));
        // Found for another editor version (the person updated since): nothing.
        Fake g;
        g.check.setVersion(QStringLiteral("0.4.2"));
        g.settings.setUpdateCheckedAt(QDateTime::currentDateTimeUtc());
        g.settings.setUpdateFound(f.settings.updateFound());
        g.check.checkIfDue();
        QCOMPARE(g.check.state(), UpdateCheck::State::Idle);
    }

    // Switched off, or a development build: no automatic check (no process, no time kept); explicit checks still run.
    void notDue()
    {
        Fake f;
        fakeAnswer(answer("0.4.0", "0.4.1", true));
        f.settings.setCheckUpdates(false);
        f.check.checkIfDue();
        QVERIFY(!f.check.running());
        QVERIFY(!f.settings.updateCheckedAt().isValid());
        f.settings.setCheckUpdates(true);
        f.check.setVersion(QStringLiteral("0.4.0-dev"));
        f.check.checkIfDue();
        QVERIFY(!f.check.running());
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Newer);
    }

    // Explicit answers that automatic checks keep to themselves: up to date, and failures.
    void explicitAnswers()
    {
        Fake f;
        fakeAnswer(answer("0.4.0", "0.4.0", false));
        f.check.checkIfDue();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Idle);
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::UpToDate);
        f.check.download(); // nothing to download
        QVERIFY(f.opened.isEmpty());
        f.check.dismiss();
        QCOMPARE(f.check.state(), UpdateCheck::State::Idle);
        QVERIFY(f.settings.updateDismissed().isEmpty());

        fakeAnswer({}, "flag provided but not defined: -check\n", 2);
        f.settings.setUpdateCheckedAt({});
        f.check.checkIfDue();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Idle);
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Failed);
        QVERIFY(f.check.result().error.contains(QLatin1String("-check")));

        // No yakbd at all (where none is beside the test or on the PATH).
        AppSettings s;
        KblDocument doc;
        ReportModel report;
        Cli none(&doc, &report, &s);
        none.locate();
        if (!none.available()) {
            UpdateCheck c(&none, &s);
            c.setVersion(QStringLiteral("0.4.0"));
            c.checkIfDue();
            QVERIFY(!c.running());
            c.checkNow();
            QCOMPARE(c.state(), UpdateCheck::State::Failed);
            QVERIFY(!c.result().error.isEmpty());
        }
    }

    // In the window: Help › Check for Updates…, the bar's text, Download, Dismiss and Close; Preferences' switch.
    void barInWindow()
    {
        AppSettings settings;
        settings.setStyleName(qApp->style()->name());
        settings.setCliPath(QCoreApplication::applicationFilePath());
        settings.apply();
        KblDocument doc;
        ReportModel report;
        SchemaModel schema;
        Cli cli(&doc, &report, &settings);
        cli.locate();
        MainWindow win(&doc, &report, &schema, &cli, &settings);
        QList<QUrl> opened;
        win.updates()->setVersion(QStringLiteral("0.4.0"));
        win.updates()->setDownloads(false);
        win.updates()->setOpener([&opened](const QUrl &u) {
            opened << u;
            return true;
        });
        win.resize(1000, 640);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        auto *bar = win.findChild<QWidget *>(QStringLiteral("updateBar"));
        QVERIFY(bar);
        QVERIFY(!bar->isVisible());

        fakeAnswer(answer("0.4.0", "0.4.1", true));
        auto *action = win.findChild<QAction *>(QStringLiteral("checkUpdatesAction"));
        QVERIFY(action);
        QCOMPARE(action->text().remove(QLatin1Char('&')), QStringLiteral("Check for Updates…"));
        action->trigger();
        QTRY_VERIFY(bar->isVisible());
        QVERIFY(win.updates()->waitForFinished());
        auto *text = bar->findChild<QLabel *>(QStringLiteral("updateText"));
        auto *download = bar->findChild<QPushButton *>(QStringLiteral("updateDownload"));
        auto *dismiss = bar->findChild<QPushButton *>(QStringLiteral("updateDismiss"));
        QCOMPARE(text->text(), QStringLiteral("YAKBD Editor 0.4.1 is available. This is 0.4.0."));
        QVERIFY(download->isVisible());
        QCOMPARE(dismiss->text(), QStringLiteral("Dismiss"));
        shoot(win, settings, QStringLiteral("update-bar"));
        download->click();
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().toString(), QStringLiteral("https://github.com/yakbd/yakbd-gui/releases/tag/v0.4.1"));
        dismiss->click();
        QVERIFY(!bar->isVisible());

        fakeAnswer(answer("0.4.0", "0.4.0", false));
        action->trigger();
        QVERIFY(win.updates()->waitForFinished());
        QVERIFY(bar->isVisible());
        QCOMPARE(text->text(), QStringLiteral("YAKBD Editor 0.4.0 is up to date."));
        QVERIFY(!download->isVisible());
        QCOMPARE(dismiss->text(), QStringLiteral("Close"));
        dismiss->click();
        QVERIFY(!bar->isVisible());

        // Preferences › Updates: the switch is the setting.
        win.showSettings();
        auto *prefs = win.findChild<SettingsWindow *>(QStringLiteral("settingsWindow"));
        QVERIFY(prefs);
        auto *box = prefs->findChild<QCheckBox *>(QStringLiteral("checkUpdates"));
        QVERIFY(box);
        QVERIFY(box->isChecked());
        box->click();
        QVERIFY(!settings.checkUpdates());
        settings.setCheckUpdates(true);
        QVERIFY(box->isChecked());
        prefs->close();
    }

    // The bar comes first in Tab order, as it is first on screen: Download, Dismiss, then the empty state's buttons
    // or, with a layout open, the navigation. Dismissed from the keyboard, focus goes on to what follows it.
    void barInTabOrder()
    {
        AppSettings settings;
        settings.setStyleName(qApp->style()->name());
        settings.setCliPath(QCoreApplication::applicationFilePath());
        settings.apply();
        KblDocument doc;
        ReportModel report;
        SchemaModel schema;
        Cli cli(&doc, &report, &settings);
        cli.locate();
        MainWindow win(&doc, &report, &schema, &cli, &settings);
        win.updates()->setVersion(QStringLiteral("0.4.0"));
        win.updates()->setDownloads(false);
        win.resize(1000, 640);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        auto *download = win.findChild<QPushButton *>(QStringLiteral("updateDownload"));
        auto *dismiss = win.findChild<QPushButton *>(QStringLiteral("updateDismiss"));
        // The next widgets Tab reaches from a widget: the focus chain without hidden, disabled or untabbable ones.
        const auto next = [](QWidget *from, int n) {
            QStringList names;
            for (QWidget *w = from->nextInFocusChain(); w != from && names.size() < n; w = w->nextInFocusChain())
                if (w->isVisible() && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus))
                    names << w->objectName();
            return names;
        };
        const auto showNewer = [&] {
            fakeAnswer(answer("0.4.0", "0.4.1", true));
            win.findChild<QAction *>(QStringLiteral("checkUpdatesAction"))->trigger();
            QVERIFY(win.updates()->waitForFinished());
            QTRY_VERIFY(download->isVisible() && dismiss->isVisible());
        };

        showNewer();
        QCOMPARE(next(download, 3), (QStringList{QStringLiteral("updateDismiss"), QStringLiteral("emptyOpen"),
                                                 QStringLiteral("emptyNew")}));

        QVERIFY(win.openPath(QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QStringLiteral("minimal-qwerty.kbl.json"))));
        QCOMPARE(next(download, 2), (QStringList{QStringLiteral("updateDismiss"), QStringLiteral("sidebar")}));

        win.activateWindow();
        dismiss->setFocus(Qt::TabFocusReason);
        if (!dismiss->hasFocus())
            QSKIP("the desktop did not activate the window, so it has no keyboard focus");
        QTest::keyClick(dismiss, Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget()->objectName(), QStringLiteral("sidebar"));
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Backtab);
        QCOMPARE(QApplication::focusWidget(), dismiss);
        QTest::keyClick(dismiss, Qt::Key_Space);
        QTRY_VERIFY(!win.findChild<QWidget *>(QStringLiteral("updateBar"))->isVisible());
        QVERIFY(QApplication::focusWidget());
        QCOMPARE(QApplication::focusWidget()->objectName(), QStringLiteral("sidebar"));
    }

    // Download and install with the fake yakbd: the command, progress, the downloaded file and what Install now and
    // Show in folder open; failures (an error, a yakbd without -download) offer the release page.
    void downloadAndInstall()
    {
        Fake f;
        f.check.setDownloads(true);
        f.check.setDownloadFolder(tmp.path());
        QStringList started;
        f.check.setStarter([&started](const QString &p) {
            started << p;
            return true;
        });
        fakeAnswer(answer("0.4.0", "0.4.1", true));
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Newer);

        const QString file = QDir(tmp.path()).filePath(QStringLiteral("yakbd-gui-setup.exe"));
        QByteArray final = answer("0.4.0", "0.4.1", true);
        final.chop(1);
        final += ",\"file\":\"" + file.toUtf8() + "\",\"kind\":\"setup\"}";
        fakeAnswer("{\"event\":\"download\",\"part\":\"" + file.toUtf8() + ".part\",\"size\":1000}\n"
                   "{\"event\":\"progress\",\"received\":500,\"size\":1000}\n{\"event\":\"later\"}\n"
                   + final + "\n");
        QSignalSpy progress(&f.check, &UpdateCheck::progressChanged);
        f.check.download();
        QCOMPARE(f.check.state(), UpdateCheck::State::Downloading);
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Downloaded);
        QVERIFY(progress.count() >= 2);
        QCOMPARE(f.check.downloadInfo().file, file);
        QCOMPARE(f.check.downloadInfo().kind, QStringLiteral("setup"));
        QFile args(qEnvironmentVariable("YAKBD_FAKE_ARGS"));
        QVERIFY(args.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(args.readAll().trimmed()),
                 QStringLiteral("version -check -json -product editor -current 0.4.0 -download ") + QDir::toNativeSeparators(tmp.path()));
        QVERIFY(f.opened.isEmpty()); // nothing opened by itself

        f.check.checkNow(); // Help › Check for Updates… keeps the downloaded file's bar
        QCOMPARE(f.check.state(), UpdateCheck::State::Downloaded);
        QVERIFY(!f.check.running());
        f.check.showInFolder();
        QCOMPARE(f.opened.value(0), QUrl::fromLocalFile(tmp.path()));
        QSignalSpy install(&f.check, &UpdateCheck::installRequested);
        f.check.install();
        QCOMPARE(install.count(), 1);
        QVERIFY(f.check.launch());
        QCOMPARE(f.opened.value(1), QUrl::fromLocalFile(file)); // the setup, opened as the file manager opens it
        QVERIFY(started.isEmpty());

        // An AppImage is started; a failed start says so.
        final.replace("\"setup\"", "\"appimage\"");
        fakeAnswer(final + "\n");
        f.check.dismiss();
        f.check.checkNow(); // the fake answers the check with the same line
        QVERIFY(f.check.waitForFinished());
        f.check.download();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::Downloaded);
        QVERIFY(f.check.launch());
        QCOMPARE(started, QStringList{file});
        f.check.setStarter([](const QString &) { return false; });
        f.check.dismiss();
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        f.check.download();
        QVERIFY(f.check.waitForFinished());
        QVERIFY(!f.check.launch());
        QCOMPARE(f.check.state(), UpdateCheck::State::DownloadFailed);
        QVERIFY(f.check.result().error.contains(QLatin1String("could not be started")));

        // yakbd says why: the bar says it and offers the release page.
        fakeAnswer(answer("0.4.0", "0.4.1", true));
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        QByteArray failed = answer("0.4.0", "0.4.1", true);
        failed.chop(1);
        failed += ",\"error\":\"downloading yakbd-gui-setup.exe: SHA-256 0f, release.json says 1e\"}\n";
        fakeAnswer(failed, "yakbd version: downloading ...\n", 1);
        f.check.download();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::DownloadFailed);
        QCOMPARE(f.check.result().error, QStringLiteral("downloading yakbd-gui-setup.exe: SHA-256 0f, release.json says 1e"));
        f.opened.clear();
        f.check.openReleasePage();
        QCOMPARE(f.opened, (QList<QUrl>{QUrl(QStringLiteral("https://github.com/yakbd/yakbd-gui/releases/tag/v0.4.1"))}));

        // A yakbd before 0.6.0: no -download.
        fakeAnswer(answer("0.4.0", "0.4.1", true));
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        fakeAnswer({}, "flag provided but not defined: -download\nUsage: ...\n", 2);
        f.check.download();
        QVERIFY(f.check.waitForFinished());
        QCOMPARE(f.check.state(), UpdateCheck::State::DownloadFailed);
        QCOMPARE(f.check.result().error, QStringLiteral("yakbd cannot download (flag provided but not defined: -download)"));
    }

    // Cancel stops yakbd and deletes the partial file it named; the bar offers the newer version again.
    void downloadCancel()
    {
        Fake f;
        f.check.setDownloads(true);
        f.check.setDownloadFolder(tmp.path());
        fakeAnswer(answer("0.4.0", "0.4.1", true));
        f.check.checkNow();
        QVERIFY(f.check.waitForFinished());
        const QString part = QDir(tmp.path()).filePath(QStringLiteral("yakbd-gui-setup.exe.part"));
        fakeAnswer("{\"event\":\"download\",\"part\":\"" + part.toUtf8() + "\",\"size\":1000}\n");
        qputenv("YAKBD_FAKE_TOUCH", part.toLocal8Bit());
        qputenv("YAKBD_FAKE_SLEEP_MS", "20000");
        f.check.download();
        QTRY_COMPARE(f.check.downloadInfo().part, part);
        QVERIFY(QFile::exists(part));
        f.check.cancelDownload();
        qunsetenv("YAKBD_FAKE_TOUCH");
        qunsetenv("YAKBD_FAKE_SLEEP_MS");
        QCOMPARE(f.check.state(), UpdateCheck::State::Newer);
        QVERIFY(!f.check.running());
        QVERIFY(!QFile::exists(part));
    }

    // In the window: the bar's buttons through the download, and Install now closes the window (no unsaved changes).
    void installInWindow()
    {
        AppSettings settings;
        settings.setStyleName(qApp->style()->name());
        settings.setCliPath(QCoreApplication::applicationFilePath());
        settings.apply();
        KblDocument doc;
        ReportModel report;
        SchemaModel schema;
        Cli cli(&doc, &report, &settings);
        cli.locate();
        MainWindow win(&doc, &report, &schema, &cli, &settings);
        QList<QUrl> opened;
        win.updates()->setVersion(QStringLiteral("0.4.0"));
        win.updates()->setDownloads(true);
        win.updates()->setDownloadFolder(tmp.path());
        win.updates()->setOpener([&opened](const QUrl &u) {
            opened << u;
            return true;
        });
        win.resize(1000, 640);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        auto *bar = win.findChild<QWidget *>(QStringLiteral("updateBar"));
        const auto button = [bar](const char *name) { return bar->findChild<QPushButton *>(QLatin1String(name)); };
        auto *text = bar->findChild<QLabel *>(QStringLiteral("updateText"));
        fakeAnswer(answer("0.4.0", "0.4.1", true));
        win.updates()->checkNow();
        QVERIFY(win.updates()->waitForFinished());
        QCOMPARE(button("updateDownload")->text(), QStringLiteral("Download and install"));
        QVERIFY(!button("updateInstall")->isVisible() && !button("updateCancel")->isVisible());

        const QString file = QDir(tmp.path()).filePath(QStringLiteral("yakbd-gui-setup.exe"));
        QByteArray final = answer("0.4.0", "0.4.1", true);
        final.chop(1);
        final += ",\"file\":\"" + file.toUtf8() + "\",\"kind\":\"setup\"}\n";
        fakeAnswer("{\"event\":\"download\",\"part\":\"" + file.toUtf8() + ".part\",\"size\":2000000}\n"
                   "{\"event\":\"progress\",\"received\":1000000,\"size\":2000000}\n" + final);
        qputenv("YAKBD_FAKE_SLEEP_MS", "1500");
        button("updateDownload")->click();
        QTRY_VERIFY(text->text().contains(QLatin1String("of")));
        auto *progress = bar->findChild<QProgressBar *>(QStringLiteral("updateProgress"));
        QVERIFY(progress->isVisible() && button("updateCancel")->isVisible() && !button("updateDismiss")->isVisible());
        QCOMPARE(progress->value(), 500);
        shoot(win, settings, QStringLiteral("update-downloading"));
        QVERIFY(win.updates()->waitForFinished());
        qunsetenv("YAKBD_FAKE_SLEEP_MS");
        QCOMPARE(text->text(), QStringLiteral("YAKBD Editor 0.4.1 is downloaded: ") + QDir::toNativeSeparators(file));
        QVERIFY(button("updateInstall")->isVisible() && button("updateFolder")->isVisible() && !progress->isVisible());
        QCOMPARE(button("updateInstall")->text(), QStringLiteral("Install now"));
        shoot(win, settings, QStringLiteral("update-downloaded"));
        button("updateInstall")->click();
        QCOMPARE(opened, (QList<QUrl>{QUrl::fromLocalFile(file)}));
        QTRY_VERIFY(!win.isVisible());
    }

    // Install now with unsaved changes: the window asks first; Cancel keeps the editor open with nothing started,
    // Discard starts the setup and closes the window.
    void installAsksToSave()
    {
        AppSettings settings;
        settings.setStyleName(qApp->style()->name());
        settings.setCliPath(QCoreApplication::applicationFilePath());
        settings.apply();
        KblDocument doc;
        ReportModel report;
        SchemaModel schema;
        Cli cli(&doc, &report, &settings);
        cli.locate();
        MainWindow win(&doc, &report, &schema, &cli, &settings);
        auto asker = std::make_unique<ScriptedAsker>();
        ScriptedAsker *answers = asker.get();
        win.setAsker(std::move(asker));
        QList<QUrl> opened;
        win.updates()->setVersion(QStringLiteral("0.4.0"));
        win.updates()->setDownloads(true);
        win.updates()->setDownloadFolder(tmp.path());
        win.updates()->setOpener([&opened](const QUrl &u) {
            opened << u;
            return true;
        });
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        QVERIFY(win.openPath(QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QStringLiteral("minimal-qwerty.kbl.json"))));
        doc.setValueAt(QStringLiteral("/metadata/name"), QStringLiteral("Edited"));
        QVERIFY(doc.dirty());

        fakeAnswer(answer("0.4.0", "0.4.1", true));
        win.updates()->checkNow();
        QVERIFY(win.updates()->waitForFinished());
        const QString file = QDir(tmp.path()).filePath(QStringLiteral("yakbd-gui-setup.exe"));
        QByteArray final = answer("0.4.0", "0.4.1", true);
        final.chop(1);
        final += ",\"file\":\"" + file.toUtf8() + "\",\"kind\":\"setup\"}\n";
        fakeAnswer(final);
        win.updates()->download();
        QVERIFY(win.updates()->waitForFinished());
        QCOMPARE(win.updates()->state(), UpdateCheck::State::Downloaded);

        answers->next = Asker::Unsaved::Cancel;
        win.updates()->install();
        QCOMPARE(answers->asked, 1);
        QVERIFY(opened.isEmpty());
        QVERIFY(win.isVisible());
        QCOMPARE(win.updates()->state(), UpdateCheck::State::Downloaded);

        answers->next = Asker::Unsaved::Discard;
        win.updates()->install();
        QCOMPARE(answers->asked, 2);
        QCOMPARE(opened, (QList<QUrl>{QUrl::fromLocalFile(file)}));
        QTRY_VERIFY(!win.isVisible());
    }

    // The real yakbd with a release.json on 127.0.0.1: newer, the same version, and nothing listening.
    void realCliEndToEnd()
    {
        if (realCli.isEmpty())
            QSKIP("no YAKBD_CLI");
#ifndef YAKBD_TEST_SERVER
        QSKIP("built without Qt Network (Windows: the guest run serves release.json with PowerShell)");
#else
        qputenv("YAKBD_CLI", realCli);
        AppSettings settings;
        KblDocument doc;
        ReportModel report;
        Cli cli(&doc, &report, &settings);
        cli.locate();
        qunsetenv("YAKBD_CLI");
        QVERIFY2(cli.available(), qPrintable(cli.problem()));
        UpdateCheck check(&cli, &settings);
        check.setVersion(QStringLiteral("0.4.0"));
        ReleaseServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        server.body = R"({"format":1,"product":"yakbd-gui","version":"0.4.1","tag":"v0.4.1",)"
                      R"("page":"https://github.com/yakbd/yakbd-gui/releases/tag/v0.4.1","assets":{}})";
        qputenv("YAKBD_UPDATE_URL", server.url());
        check.checkNow();
        QVERIFY(check.waitForFinished());
        qunsetenv("YAKBD_UPDATE_URL");
        if (check.state() == UpdateCheck::State::Failed && check.result().error.contains(QLatin1String("-check")))
            QSKIP(qPrintable(QStringLiteral("yakbd %1 has no version -check").arg(cli.version())));
        QCOMPARE(check.state(), UpdateCheck::State::Newer);
        QCOMPARE(check.result().latest, QStringLiteral("0.4.1"));
        QCOMPARE(server.requests, 1);
        QVERIFY2(server.lastRequest.contains("GET /release.json"), server.lastRequest.constData());

        // Release 0.4.0 through the automatic path (YAKBD_UPDATE_URL lets a development build check): above
        // 0.4.0-dev (a pre-release is below its release), so it shows; for 0.4.0 itself the editor is up to date.
        server.body.replace("0.4.1", "0.4.0");
        qputenv("YAKBD_UPDATE_URL", server.url());
        check.setVersion(QStringLiteral("0.4.0-dev"));
        settings.setUpdateCheckedAt({});
        check.checkIfDue();
        QVERIFY(check.running());
        QVERIFY(check.waitForFinished());
        QCOMPARE(check.state(), UpdateCheck::State::Newer);
        QCOMPARE(check.result().latest, QStringLiteral("0.4.0"));
        check.setVersion(QStringLiteral("0.4.0"));
        check.checkNow();
        QVERIFY(check.waitForFinished());
        QCOMPARE(check.state(), UpdateCheck::State::UpToDate);

        // Nothing listening: one line saying why, no hang.
        const QByteArray url = server.url();
        server.close();
        qputenv("YAKBD_UPDATE_URL", url);
        check.checkNow();
        QVERIFY(check.waitForFinished());
        qunsetenv("YAKBD_UPDATE_URL");
        QCOMPARE(check.state(), UpdateCheck::State::Failed);
        QVERIFY(!check.result().error.isEmpty());
#endif
    }

    // Download and install with the real yakbd (one with -download) and a release served on 127.0.0.1.
    void realCliDownload()
    {
        if (realCli.isEmpty())
            QSKIP("no YAKBD_CLI");
#ifndef YAKBD_TEST_SERVER
        QSKIP("built without Qt Network");
#else
        qputenv("YAKBD_CLI", realCli);
        AppSettings settings;
        KblDocument doc;
        ReportModel report;
        Cli cli(&doc, &report, &settings);
        cli.locate();
        qunsetenv("YAKBD_CLI");
        QVERIFY2(cli.available(), qPrintable(cli.problem()));
        UpdateCheck check(&cli, &settings);
        ReleaseServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        // Download and install end to end (a yakbd with -download, an editor file for this machine): the file lands in
        // the folder, checked against release.json.
        check.setVersion(QStringLiteral("0.4.0"));
        check.setDownloads(true);
        check.setDownloadFolder(tmp.path());
        const QString asset =
#if defined(Q_OS_MACOS)
            QStringLiteral("yakbd-gui.dmg");
#elif defined(Q_PROCESSOR_ARM_64)
            QStringLiteral("yakbd-gui-aarch64.AppImage");
#else
            QStringLiteral("yakbd-gui-x86_64.AppImage");
#endif
        const QByteArray data = QByteArray("the new editor ").repeated(1000);
        server.files.insert("/" + asset.toUtf8(), data);
        server.body = "{\"format\":1,\"product\":\"yakbd-gui\",\"version\":\"0.4.1\",\"tag\":\"v0.4.1\","
                      "\"page\":\"https://github.com/yakbd/yakbd-gui/releases/tag/v0.4.1\",\"assets\":{\""
                      + asset.toUtf8() + "\":{\"size\":" + QByteArray::number(data.size()) + ",\"sha256\":\""
                      + QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() + "\"}}}";
        qputenv("YAKBD_UPDATE_URL", server.url());
        check.checkNow();
        QVERIFY(check.waitForFinished());
        QCOMPARE(check.state(), UpdateCheck::State::Newer);
        check.download();
        QVERIFY(check.waitForFinished());
        qunsetenv("YAKBD_UPDATE_URL");
        if (check.state() == UpdateCheck::State::DownloadFailed && check.result().error.contains(QLatin1String("-download")))
            QSKIP(qPrintable(QStringLiteral("yakbd %1 has no -download").arg(cli.version())));
        QVERIFY2(check.state() == UpdateCheck::State::Downloaded, qPrintable(check.result().error));
        QCOMPARE(check.downloadInfo().file, QDir(tmp.path()).filePath(asset));
        QFile got(check.downloadInfo().file);
        QVERIFY(got.open(QIODevice::ReadOnly));
        QCOMPARE(got.readAll(), data);
        QVERIFY(!QFile::exists(check.downloadInfo().file + QStringLiteral(".part")));
#endif
    }

private:
    // YAKBD_SHOTS: the window with the bar, in light and dark (offscreen: Fusion with the editor's palettes).
    static void shoot(MainWindow &win, AppSettings &settings, const QString &name)
    {
        const QString dir = qEnvironmentVariable("YAKBD_SHOTS");
        if (dir.isEmpty())
            return;
        QDir().mkpath(dir);
        for (const char *mode : {"light", "dark"}) {
            settings.setAppearance(QLatin1String(mode));
            QTest::qWait(50);
            QVERIFY(win.grab().save(QDir(dir).filePath(name + QLatin1Char('-') + QLatin1String(mode) + QStringLiteral(".png"))));
        }
        settings.setAppearance(QStringLiteral("system"));
    }
};

// Started as "<this program> version ..." the test is the fake yakbd: `version` prints 0.13.0, `version -check ...`
// writes its arguments to YAKBD_FAKE_ARGS and answers with YAKBD_FAKE_OUT / _ERR / _EXIT; other commands are unknown.
int main(int argc, char **argv)
{
    if (argc >= 2 && std::strcmp(argv[1], "version") == 0) {
        if (argc == 2) {
            std::puts("yakbd 0.13.0");
            return 0;
        }
        if (const char *path = std::getenv("YAKBD_FAKE_ARGS")) {
            if (FILE *f = std::fopen(path, "wb")) {
                for (int i = 1; i < argc; ++i)
                    std::fprintf(f, i > 1 ? " %s" : "%s", argv[i]);
                std::fclose(f);
            }
        }
        const char *out = std::getenv("YAKBD_FAKE_OUT"), *err = std::getenv("YAKBD_FAKE_ERR"), *code = std::getenv("YAKBD_FAKE_EXIT");
        if (const char *touch = std::getenv("YAKBD_FAKE_TOUCH")) // the download's partial file
            if (FILE *f = std::fopen(touch, "wb"))
                std::fclose(f);
        std::fputs(out ? out : "", stdout);
        std::fputs(err ? err : "", stderr);
        std::fflush(stdout);
        if (const char *sleep = std::getenv("YAKBD_FAKE_SLEEP_MS")) // a download that takes its time (Cancel)
            QThread::msleep(std::atoi(sleep));
        return code ? std::atoi(code) : 0;
    }
    if (argc >= 2 && argv[1][0] != '-')
        return 2; // any other yakbd command: a usage error, as for a target this yakbd does not have
    QApplication app(argc, argv);
    TestUpdates t;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&t, argc, argv);
}

#include "tst_updates.moc"
