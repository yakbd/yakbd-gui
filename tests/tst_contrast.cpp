// High contrast: with a contrast palette (black, white, yellow links, cyan selection, green disabled text, as the
// Windows contrast themes give it) under Fusion, the painted keyboards and the Problems panel use only palette
// colours and their blends (antialiasing, the caps' edges). Nothing hard-coded may show through.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/mainwindow.h"
#include "ui/pages/jsonedit.h"
#include "ui/pages/jsonpage.h"
#include "ui/platform.h"
#include "ui/views/keydeckview.h"
#include "ui/views/touchdeckview.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QStyle>
#include <QStyleFactory>
#include <QTextBlock>
#include <QTest>

using namespace kbl;

class TestContrast : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;
    QList<QColor> colours;

    static QString data(const char *name)
    {
        return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
    }

    static QPalette contrastPalette()
    {
        const QColor black(0, 0, 0), white(255, 255, 255), yellow(255, 255, 0), cyan(0x1a, 0xeb, 0xff),
            green(0x3f, 0xf2, 0x3f);
        QPalette p(white, black, black, black, black, white, white, black, black);
        p.setColor(QPalette::WindowText, white);
        p.setColor(QPalette::Text, white);
        p.setColor(QPalette::ButtonText, white);
        p.setColor(QPalette::Base, black);
        p.setColor(QPalette::AlternateBase, black);
        p.setColor(QPalette::Window, black);
        p.setColor(QPalette::Button, black);
        p.setColor(QPalette::Highlight, cyan);
        p.setColor(QPalette::HighlightedText, black);
        p.setColor(QPalette::Link, yellow);
        p.setColor(QPalette::LinkVisited, yellow);
        p.setColor(QPalette::PlaceholderText, green);
        p.setColor(QPalette::ToolTipBase, black);
        p.setColor(QPalette::ToolTipText, white);
        for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            p.setColor(QPalette::Disabled, role, green);
        p.setColor(QPalette::Disabled, QPalette::Highlight, black);
        return p;
    }

    // True when c is one of the colours or lies on the line between two of them (per channel, within 8 levels).
    bool fromPalette(QRgb c) const
    {
        const int r = qRed(c), g = qGreen(c), b = qBlue(c);
        for (int i = 0; i < colours.size(); ++i) {
            const QColor a = colours[i];
            for (int j = i; j < colours.size(); ++j) {
                const QColor z = colours[j];
                const int dr = z.red() - a.red(), dg = z.green() - a.green(), db = z.blue() - a.blue();
                const int len = dr * dr + dg * dg + db * db;
                double t = len ? double((r - a.red()) * dr + (g - a.green()) * dg + (b - a.blue()) * db) / len : 0;
                t = qBound(0.0, t, 1.0);
                if (qAbs(a.red() + dr * t - r) <= 8 && qAbs(a.green() + dg * t - g) <= 8 && qAbs(a.blue() + db * t - b) <= 8)
                    return true;
            }
        }
        return false;
    }

    // The share of the widget's pixels that come from the palette; saves the grab next to the test for a look.
    double share(QWidget *w, const QString &name)
    {
        const QImage img = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
        img.save(QDir::current().filePath(QStringLiteral("contrast-%1.png").arg(name)));
        qint64 good = 0, all = 0;
        QHash<QRgb, bool> seen;
        for (int y = 0; y < img.height(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) {
                const QRgb c = line[x] | 0xff000000;
                auto it = seen.find(c);
                if (it == seen.end())
                    it = seen.insert(c, fromPalette(c));
                good += it.value() ? 1 : 0;
                ++all;
            }
        }
        return all ? double(good) / all : 0;
    }

private slots:
    void initTestCase()
    {
        qApp->setQuitOnLastWindowClosed(false);
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        QApplication::setPalette(contrastPalette());
        // Grey antialiasing only: subpixel (LCD) text, the default of some fontconfig setups (Ubuntu 24.04), gives colour
        // fringes off the palette that the share below would count against the widget.
        QFont font = QApplication::font();
        font.setStyleStrategy(QFont::NoSubpixelAntialias);
        QApplication::setFont(font);
        const QPalette p = QApplication::palette();
        for (auto role : {QPalette::Window, QPalette::WindowText, QPalette::Highlight, QPalette::Link,
                          QPalette::PlaceholderText})
            colours << p.color(role);
        colours << QColor(0x3f, 0xf2, 0x3f); // disabled text
        AppSettings::setPersistent(false);
        settings = new AppSettings(this);
        settings->setStyleName(qApp->style()->name());
        settings->apply();
        doc = new KblDocument(this);
        report = new ReportModel(this);
        schema = new SchemaModel(this);
        cli = new Cli(doc, report, settings, this);
        win = new MainWindow(doc, report, schema, cli, settings);
        win->resize(1280, 800);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QVERIFY(win->openPath(data("touch-onscreen-targets.kbl.json")));
    }

    void cleanupTestCase() { delete win; }

    // On Windows the editor picks Fusion when the system asks for high contrast (WinUI3Style draws no contrast look).
    void contrastPicksFusionOnWindows()
    {
        const QStringList keys{QStringLiteral("windows11"), QStringLiteral("winui3"), QStringLiteral("Fusion")};
        QCOMPARE(ui::preferredStyle(QStringLiteral("windows"), keys, true), QStringLiteral("fusion"));
        QCOMPARE(ui::preferredStyle(QStringLiteral("windows"), keys, false), QStringLiteral("winui3"));
        QCOMPARE(ui::preferredStyle(QStringLiteral("linux"), keys, true), QString());
    }

    void keyboardDeck()
    {
        QVERIFY(win->showPage(QStringLiteral("keyboard")));
        auto *deck = win->findChild<KeyDeckView *>(QStringLiteral("keyboardView"));
        QVERIFY(deck);
        deck->setSelected(QStringLiteral("KeyQ"));
        deck->setFocus();
        QApplication::processEvents();
        const double s = share(deck, QStringLiteral("keyboard"));
        QVERIFY2(s >= 0.95, qPrintable(QStringLiteral("%1 % palette pixels").arg(s * 100, 0, 'f', 1)));
    }

    void touchDeck()
    {
        QVERIFY(win->showPage(QStringLiteral("touch")));
        auto *deck = win->findChild<TouchDeckView *>(QStringLiteral("touchView"));
        QVERIFY(deck);
        deck->setSelected(TouchDeckView::placeName(0, 0));
        QApplication::processEvents();
        const double s = share(deck, QStringLiteral("touch"));
        QVERIFY2(s >= 0.95, qPrintable(QStringLiteral("%1 % palette pixels").arg(s * 100, 0, 'f', 1)));
    }

    void problemsPanel()
    {
        auto *panel = win->findChild<QWidget *>(QStringLiteral("problemsPanel"));
        QVERIFY(panel && panel->isVisible());
        const double s = share(panel, QStringLiteral("problems"));
        QVERIFY2(s >= 0.95, qPrintable(QStringLiteral("%1 % palette pixels").arg(s * 100, 0, 'f', 1)));
    }

    // The JSON page's pending changes under high contrast: no tints, only the gutter marks and the strikethrough.
    void jsonPendingChanges()
    {
        QVERIFY(win->showPage(QStringLiteral("json")));
        auto *page = qobject_cast<JsonPage *>(win->pageIfCreated(QStringLiteral("json")));
        QVERIFY(page);
        page->select(QStringLiteral("/metadata"));
        auto *text = page->findChild<JsonEdit *>(QStringLiteral("jsonText"));
        QVERIFY(text);
        QTextCursor c(text->document()->findBlockByNumber(2));
        c.movePosition(QTextCursor::EndOfBlock);
        c.insertText(QStringLiteral("\n\"added\": 1,"));
        c.movePosition(QTextCursor::NextBlock);
        c.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        QVERIFY(!text->changes().isEmpty());
        text->setTinted(false);
        QApplication::processEvents();
        const double s = share(text, QStringLiteral("json"));
        QVERIFY2(s >= 0.95, qPrintable(QStringLiteral("%1 % palette pixels").arg(s * 100, 0, 'f', 1)));
        text->setTinted(true);
        QVERIFY(share(text, QStringLiteral("json-tinted")) < s); // the tints are what the switch takes away
        page->select(QString());
    }

    // The taskbar icon section: palette colours only, but for its preview, which shows the icon on a fixed light and
    // dark taskbar (the two colours the preview paints whatever the theme).
    void taskbarIconSection()
    {
        QVERIFY(win->openPath(data("indicator-icon.kbl.json")));
        QVERIFY(win->showPage(QStringLiteral("windows")));
        auto *section = win->findChild<QWidget *>(QStringLiteral("indicatorIcon"));
        auto *preview = section ? section->findChild<QWidget *>(QStringLiteral("indicatorIconPreview")) : nullptr;
        QVERIFY(preview && preview->isVisible());
        const QImage img = preview->grab().toImage().convertToFormat(QImage::Format_RGB32);
        int light = 0, dark = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) {
                light += img.pixel(x, y) == qRgb(0xEE, 0xEE, 0xEE);
                dark += img.pixel(x, y) == qRgb(0x1C, 0x1C, 0x1C);
            }
        QVERIFY(light > 44 * 48 / 2 && dark > 44 * 48 / 2);
        preview->hide();
        QApplication::processEvents();
        const double s = share(section, QStringLiteral("taskbar-icon"));
        preview->show();
        QVERIFY2(s >= 0.95, qPrintable(QStringLiteral("%1 % palette pixels").arg(s * 100, 0, 'f', 1)));
    }
};

QTEST_MAIN(TestContrast)
#include "tst_contrast.moc"
