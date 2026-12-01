// AppSettings::apply(): where the platform cannot switch the colour scheme (offscreen, a bare X session), the Fusion
// style gets the app's own palette. The style name comes from QStyle::name(), which is lower case ("fusion").
#include "appsettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QPalette>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>

using namespace kbl;

// Stands in for WinUI3Style (offscreen has no plugin): the same property name, enum keys and their order.
class ThemedStyle : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Mode themeMode READ themeMode WRITE setThemeMode)
public:
    enum Mode { System, Light, Dark };
    Q_ENUM(Mode)
    Mode themeMode() const { return m_mode; }
    void setThemeMode(Mode m)
    {
        m_mode = m;
        ++writes;
    }
    int writes = 0;

private:
    Mode m_mode = Light; // not System, so the first apply() must write it
};

class TestAppSettings : public QObject
{
    Q_OBJECT

    static bool darkWindow() { return QGuiApplication::palette().color(QPalette::Window).lightness() < 128; }

private slots:
    void initTestCase()
    {
        AppSettings::setPersistent(false);
        // The fallback is only for platforms that do not follow a requested scheme; offscreen is one.
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
        const bool follows = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
        QGuiApplication::styleHints()->unsetColorScheme();
        QVERIFY2(!follows, "this platform switches the colour scheme itself; run with QT_QPA_PLATFORM=offscreen");
        QVERIFY(!darkWindow());
    }

    void fusionGetsOwnPalette_data()
    {
        QTest::addColumn<QString>("style");
        QTest::newRow("QStyle::name()") << QStringLiteral("fusion");
        QTest::newRow("as -style writes it") << QStringLiteral("Fusion");
    }

    void fusionGetsOwnPalette()
    {
        QFETCH(QString, style);
        const QPalette platform = QGuiApplication::palette();
        AppSettings s;
        s.setStyleName(style);
        s.setAppearance(QStringLiteral("dark"));
        QVERIFY(darkWindow());
        QVERIFY(s.dark());
        s.setAppearance(QStringLiteral("light"));
        QVERIFY(!darkWindow());
        QVERIFY(!s.dark());
        s.setAppearance(QStringLiteral("system"));
        QCOMPARE(QGuiApplication::palette().color(QPalette::Window), platform.color(QPalette::Window));
    }

    void otherStylesKeepThePlatformPalette()
    {
        const QColor before = QGuiApplication::palette().color(QPalette::Window);
        AppSettings s;
        s.setStyleName(QStringLiteral("windows11"));
        s.setAppearance(QStringLiteral("dark"));
        QCOMPARE(QGuiApplication::palette().color(QPalette::Window), before);
        s.setAppearance(QStringLiteral("system"));
    }

    // A style with a theme switch of its own (WinUI3Style's themeMode) follows the appearance, at once and when it
    // changes; a style without one gets no dynamic property.
    void styleThemeModeFollowsAppearance()
    {
        ThemedStyle style;
        AppSettings s;
        s.setStyleName(QStringLiteral("winui3"), &style);
        s.apply();
        QCOMPARE(style.themeMode(), ThemedStyle::System);
        s.setAppearance(QStringLiteral("dark"));
        QCOMPARE(style.themeMode(), ThemedStyle::Dark);
        QCOMPARE(style.writes, 2);
        s.setAppearance(QStringLiteral("light"));
        QCOMPARE(style.themeMode(), ThemedStyle::Light);
        s.setAppearance(QStringLiteral("system"));
        QCOMPARE(style.themeMode(), ThemedStyle::System);

        QObject plain;
        AppSettings t;
        t.setStyleName(QStringLiteral("windows11"), &plain);
        t.setAppearance(QStringLiteral("dark"));
        QVERIFY(plain.dynamicPropertyNames().isEmpty());
        t.setAppearance(QStringLiteral("system"));
    }

    // Where a file dialog starts: its own remembered folder while it exists and is not the application's folder or
    // inside it; otherwise Downloads (home when there is none). Each output dialog remembers its own folder.
    void startFolders()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString app = tmp.filePath(QStringLiteral("app"));
        const QString downloads = tmp.filePath(QStringLiteral("Downloads"));
        const QString work = tmp.filePath(QStringLiteral("work"));
        for (const QString &d : {app + QStringLiteral("/bin"), downloads, work})
            QVERIFY(QDir().mkpath(d));
        QCOMPARE(AppSettings::chooseFolder({}, app, downloads), downloads);
        QCOMPARE(AppSettings::chooseFolder(work, app, downloads), work);
        QCOMPARE(AppSettings::chooseFolder(app, app, downloads), downloads);
        QCOMPARE(AppSettings::chooseFolder(app + QStringLiteral("/bin"), app, downloads), downloads);
        QCOMPARE(AppSettings::chooseFolder(app + QStringLiteral("x"), app, downloads), downloads); // gone
        QCOMPARE(AppSettings::chooseFolder(tmp.filePath(QStringLiteral("gone")), app, downloads), downloads);
        QCOMPARE(AppSettings::chooseFolder({}, app, tmp.filePath(QStringLiteral("none"))), QDir::homePath());

        AppSettings s;
        const QString fallback = AppSettings::chooseFolder({}, QCoreApplication::applicationDirPath(),
                                                           QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
        QCOMPARE(s.startFolder(QStringLiteral("installer")), fallback);
        QCOMPARE(s.startFolder(QStringLiteral("open")), fallback);
        s.setOutputFolder(QStringLiteral("installer"), work);
        s.setLastFolder(downloads);
        QCOMPARE(s.startFolder(QStringLiteral("installer")), work);
        QCOMPARE(s.startFolder(QStringLiteral("build")), fallback);
        QCOMPARE(s.startFolder(QStringLiteral("open")), downloads);
        QCOMPARE(s.startFolder(QStringLiteral("saveAs"), work), work);
        s.setLastFolder(QCoreApplication::applicationDirPath());
        QCOMPARE(s.startFolder(QStringLiteral("open")), fallback);
    }
};

QTEST_MAIN(TestAppSettings)
#include "tst_appsettings.moc"
