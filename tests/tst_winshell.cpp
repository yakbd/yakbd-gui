// The per-OS shell: the widget style the editor asks for (WinUI3Style on Windows, Qt's windows11 without it), the
// window's own title bar (installed on Windows through QWindowKit; its widgets are checked on every OS), and the
// Fluent icons drawn in the palette's colours. Windows-only cases skip elsewhere.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/platform.h"
#include "ui/titlebar.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMenuBar>
#include <QStyle>
#include <QStyleFactory>
#include <QTest>

using namespace kbl;

class TestWinShell : public QObject
{
    Q_OBJECT

    // Every visible pixel (alpha >= 128) of the image has this colour: antialiased edges vary only in alpha.
    static bool onlyColour(const QImage &image, const QColor &colour, int *opaque)
    {
        *opaque = 0;
        const QImage img = image.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) {
                const QRgb p = img.pixel(x, y);
                if (qAlpha(p) < 128)
                    continue;
                ++*opaque;
                if (qAbs(qRed(p) - colour.red()) > 3 || qAbs(qGreen(p) - colour.green()) > 3
                    || qAbs(qBlue(p) - colour.blue()) > 3)
                    return false;
            }
        return true;
    }

private slots:
    void preferredStyleKey()
    {
        const QString w = QStringLiteral("windows");
        QCOMPARE(ui::preferredStyle(w, {QStringLiteral("windows11"), QStringLiteral("winui3"), QStringLiteral("Fusion")}),
                 QStringLiteral("winui3"));
        // Without the plugin: Qt's own Windows 11 style (QStyleFactory may list it in any case).
        QCOMPARE(ui::preferredStyle(w, {QStringLiteral("Windows11"), QStringLiteral("Windows"), QStringLiteral("Fusion")}),
                 QStringLiteral("windows11"));
        QCOMPARE(ui::preferredStyle(w, {QStringLiteral("Fusion")}), QString());
        // macOS and Linux keep what Qt and the platform theme pick.
        QCOMPARE(ui::preferredStyle(QStringLiteral("macos"), {QStringLiteral("macos"), QStringLiteral("winui3")}), QString());
        QCOMPARE(ui::preferredStyle(QStringLiteral("linux"), {QStringLiteral("Fusion"), QStringLiteral("winui3")}), QString());
    }

    void styleArgumentWins()
    {
        QByteArray a0("yakbd-gui"), a1("-style"), a2("fusion"), a3("-style=fusion"), a4("layout.kbl.json");
        char *with[] = {a0.data(), a1.data(), a2.data()};
        char *withEq[] = {a0.data(), a3.data()};
        char *without[] = {a0.data(), a4.data()};
        QVERIFY(ui::styleArgument(3, with));
        QVERIFY(ui::styleArgument(2, withEq));
        QVERIFY(!ui::styleArgument(2, without));
    }

    void activeStyleOnWindows()
    {
#ifndef Q_OS_WIN
        QSKIP("Windows only: elsewhere the editor keeps Qt's and the platform theme's style");
#else
        if (qEnvironmentVariableIsSet("QT_STYLE_OVERRIDE"))
            QSKIP("QT_STYLE_OVERRIDE is set: the editor keeps that style");
        const QStringList keys = QStyleFactory::keys();
        ui::applyPreferredStyle(false);
        const QString want = keys.contains(QStringLiteral("winui3"), Qt::CaseInsensitive) ? QStringLiteral("winui3")
                                                                                          : QStringLiteral("windows11");
        qInfo("styles available: %s; active: %s", qPrintable(keys.join(QLatin1Char(','))),
              qPrintable(QApplication::style()->name()));
        QCOMPARE(QApplication::style()->name().toLower(), want);
#endif
    }

    // View › Appearance on Windows: WinUI3Style takes light or dark from the Windows app setting unless it is told
    // (themeMode); the style, the application palette and AppSettings::dark() agree after every switch in one run.
    void appearanceDrivesWinUI3Style()
    {
#ifndef Q_OS_WIN
        QSKIP("Windows only: WinUI3Style is a Windows plugin");
#else
        ui::applyPreferredStyle(false);
        QStyle *style = QApplication::style();
        if (!style->property("themeMode").isValid())
            QSKIP("the active style has no themeMode (no WinUI3Style plugin)");
        AppSettings::setPersistent(false);
        AppSettings settings;
        settings.setStyleName(style->name(), style);
        settings.apply();
        const bool systemDark = QApplication::palette().color(QPalette::Window).lightness() < 128;
        qInfo("appearance system: themeMode %d, window %s", style->property("themeMode").toInt(),
              qPrintable(QApplication::palette().color(QPalette::Window).name()));
        for (const char *mode : {"dark", "light", "dark", "system"}) {
            settings.setAppearance(QLatin1String(mode));
            QCoreApplication::processEvents();
            const QColor window = QApplication::palette().color(QPalette::Window);
            const bool dark = window.lightness() < 128;
            const bool want = qstrcmp(mode, "dark") == 0 || (qstrcmp(mode, "system") == 0 && systemDark);
            qInfo("appearance %s: themeMode %d, window %s, dark() %d", mode, style->property("themeMode").toInt(),
                  qPrintable(window.name()), int(settings.dark()));
            QCOMPARE(style->property("themeMode").toInt(), qstrcmp(mode, "light") == 0 ? 1 : qstrcmp(mode, "dark") == 0 ? 2 : 0);
            QCOMPARE(dark, want);
            QCOMPARE(settings.dark(), want);
            // One animation per menu: Qt's own menu effect stays off while the style animates menus (also after
            // the theme change a switch causes).
            qInfo("menu effects: style %d, Qt %d", int(style->property("motionEffects").toBool()),
                  int(QApplication::isEffectEnabled(Qt::UI_AnimateMenu)));
            QVERIFY(!(style->property("motionEffects").toBool() && QApplication::isEffectEnabled(Qt::UI_AnimateMenu)));
        }
#endif
    }

    void titleBarWidgets()
    {
        QMainWindow window;
        auto *menus = new QMenuBar;
        for (const char *m : {"&File", "&Edit", "&View", "&Layout", "&Help"})
            menus->addMenu(QString::fromLatin1(m));
        auto *bar = new ui::TitleBar(&window, menus);
        window.setMenuWidget(bar);
        window.setWindowTitle(QStringLiteral("minimal-qwerty[*] - YAKBD Editor"));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QCOMPARE(bar->menus(), menus);
        QCOMPARE(menus->parentWidget(), bar);
        QCOMPARE(menus->actions().size(), 5);
        QCOMPARE(bar->titleLabel()->text(), QStringLiteral("minimal-qwerty - YAKBD Editor"));
        window.setWindowModified(true);
        QCOMPARE(bar->titleLabel()->text(), QStringLiteral("minimal-qwerty* - YAKBD Editor"));
        QCOMPARE(bar->minimizeButton()->accessibleName(), QStringLiteral("Minimize"));
        QCOMPARE(bar->maximizeButton()->accessibleName(), QStringLiteral("Maximize"));
        QCOMPARE(bar->closeButton()->accessibleName(), QStringLiteral("Close"));
        for (QWidget *b : {static_cast<QWidget *>(bar->minimizeButton()), static_cast<QWidget *>(bar->maximizeButton()),
                           static_cast<QWidget *>(bar->closeButton())})
            QCOMPARE(b->focusPolicy(), Qt::NoFocus);
        QVERIFY(!bar->iconLabel()->pixmap().isNull() || QApplication::windowIcon().isNull());

        window.setWindowState(Qt::WindowMaximized);
        QTRY_COMPARE(bar->maximizeButton()->accessibleName(), QStringLiteral("Restore"));
        window.setWindowState(Qt::WindowNoState);
        QTRY_COMPARE(bar->maximizeButton()->accessibleName(), QStringLiteral("Maximize"));
        bar->closeButton()->click();
        QTRY_VERIFY(!window.isVisible());
    }

    void mainWindowChrome()
    {
        AppSettings::setPersistent(false);
        AppSettings settings;
        KblDocument doc;
        ReportModel report;
        SchemaModel schema;
        Cli cli(&doc, &report, &settings);
        MainWindow win(&doc, &report, &schema, &cli, &settings);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        QMenuBar *menus = win.menuBar();
        QVERIFY(menus);
        QCOMPARE(menus->actions().size(), 5);
#ifdef YAKBD_TEST_TITLE_BAR
        // Windows: the menu bar sits in the title bar; Mica is reported, never required (no GPU, transparency off).
        QCOMPARE(win.menuWidget()->objectName(), QStringLiteral("titleBar"));
        QCOMPARE(menus->parentWidget(), win.menuWidget());
        QVERIFY(win.property("yakbdMica").isValid());
        qInfo("mica %s", win.property("yakbdMica").toBool() ? "accepted" : "refused");
        auto *bar = static_cast<ui::TitleBar *>(win.menuWidget());
        QCOMPARE(bar->titleLabel()->text(), ui::TitleBar::displayTitle(&win));
        QVERIFY(!bar->titleLabel()->text().isEmpty());
        // Under Mica header sections take their vertical padding from the style sheet (QStyleSheetStyle's own
        // layout cut the WinUI3Style labels).
        if (win.property("yakbdMica").toBool())
            QVERIFY(win.styleSheet().contains(QLatin1String("QHeaderView::section")));
        // The navigation list follows every light/dark switch (it kept its first palette: white text on the light
        // window after dark -> light) and paints no fill of its own.
        auto *nav = win.findChild<QAbstractItemView *>(QStringLiteral("sidebar"));
        QVERIFY(nav);
        QVERIFY(!nav->viewport()->autoFillBackground());
        settings.setStyleName(QApplication::style()->name(), QApplication::style());
        for (const char *mode : {"dark", "light", "dark", "system"}) {
            settings.setAppearance(QLatin1String(mode));
            QCoreApplication::processEvents();
            const QColor want = QApplication::palette().color(QPalette::Text);
            QTRY_COMPARE_WITH_TIMEOUT(nav->palette().color(QPalette::Text), want, 3000);
            qInfo("appearance %s: navigation text %s", mode, qPrintable(nav->palette().color(QPalette::Text).name()));
        }
#else
        QCOMPARE(win.menuWidget(), static_cast<QWidget *>(menus));
#endif
    }

    void iconsUseThePalette()
    {
        const QPalette saved = QApplication::palette();
        QPalette pal = saved;
        pal.setColor(QPalette::Active, QPalette::WindowText, QColor(0xc0, 0x10, 0x20));
        pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x80, 0x80, 0x80));
        pal.setColor(QPalette::Active, QPalette::HighlightedText, QColor(0x10, 0xd0, 0x30));
        QApplication::setPalette(pal);
        const QStringList files = QDir(QStringLiteral(":/yakbd/icons/fluent")).entryList({QStringLiteral("*.svg")});
        QVERIFY(files.size() >= 20);
        for (const QString &f : files) {
            const QIcon icon = ui::icon(QFileInfo(f).completeBaseName());
            QVERIFY2(!icon.isNull(), qPrintable(f));
            int opaque = 0;
            QVERIFY2(onlyColour(icon.pixmap(QSize(20, 20)).toImage(), QColor(0xc0, 0x10, 0x20), &opaque), qPrintable(f));
            QVERIFY2(opaque > 0, qPrintable(f));
            QVERIFY(onlyColour(icon.pixmap(QSize(20, 20), QIcon::Disabled).toImage(), QColor(0x80, 0x80, 0x80), &opaque));
            QVERIFY(onlyColour(icon.pixmap(QSize(20, 20), QIcon::Selected).toImage(), QColor(0x10, 0xd0, 0x30), &opaque));
        }
        // A dark palette later: the same icon follows it (nothing is cached across colours).
        pal.setColor(QPalette::Active, QPalette::WindowText, Qt::white);
        QApplication::setPalette(pal);
        int opaque = 0;
        QVERIFY(onlyColour(ui::icon(QStringLiteral("keyboard_20_regular")).pixmap(QSize(20, 20)).toImage(), Qt::white, &opaque));
        // 150 %: drawn at the device pixel size, not scaled up.
        const QPixmap hi = ui::icon(QStringLiteral("keyboard_20_regular")).pixmap(QSize(20, 20), 1.5);
        QCOMPARE(hi.size(), QSize(30, 30));
        QCOMPARE(hi.devicePixelRatio(), 1.5);
        QApplication::setPalette(saved);
    }

    void actionsAndPagesHaveIcons()
    {
        AppSettings settings;
        KblDocument doc;
        ReportModel report;
        SchemaModel schema;
        Cli cli(&doc, &report, &settings);
        MainWindow win(&doc, &report, &schema, &cli, &settings);
        for (const char *name : {"newAction", "openAction", "saveAction", "undoAction", "redoAction", "preferencesAction",
                                 "validateAction", "aboutAction", "addTargetAction"})
            QVERIFY2(!win.findChild<QAction *>(QLatin1String(name))->icon().isNull(), name);
        auto *nav = win.findChild<QListWidget *>(QStringLiteral("sidebar"));
        QVERIFY(nav);
        QCOMPARE(nav->count(), 6 + int(Cli::outputs().size()) + 1);
        for (int i = 0; i < nav->count(); ++i)
            QVERIFY2(!nav->item(i)->icon().pixmap(QSize(20, 20)).isNull(), qPrintable(nav->item(i)->text()));
    }
};

QTEST_MAIN(TestWinShell)
#include "tst_winshell.moc"
