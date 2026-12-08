// The Windows Target page's "Taskbar icon" section (targets.windows.indicatorIcon, format 0.5): the CLI makes the
// icon, the section stores it in one undo step (raising a 0.4 file to 0.5), shows the CLI's warnings, a preview from
// the frame Windows picks at each scaling, the placement (the default removes the member), Save and Remove.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/asker.h"
#include "ui/mainwindow.h"
#include "ui/pages/formpage.h"
#include "ui/pages/iconsection.h"
#include "ui/wheelguard.h"

#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>

using namespace kbl;

// Answers Open with the next path the test sets, Save with another; errors are kept.
class CannedAsker : public Asker
{
public:
    QString open, save;
    QStringList openFilters, errors;
    void unsaved(QWidget *, const QString &, std::function<void(Unsaved)> done) override { done(Unsaved::Discard); }
    void openFile(QWidget *, const QString &, const QString &, const QStringList &filters, PathDone done) override
    {
        openFilters = filters;
        done(open);
    }
    void saveFile(QWidget *, const QString &, const QString &, const QStringList &, const QString &, PathDone done) override
    {
        done(save);
    }
    void folder(QWidget *, const QString &, const QString &, PathDone done) override { done({}); }
    void error(QWidget *, const QString &text) override { errors << text; }
};

class TestIcon : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;
    CannedAsker *asker = nullptr;
    QTemporaryDir tmp;
    bool cliIcon = false; // the CLI has `yakbd icon` (0.8.0 and later)

    static const inline QString ico = QStringLiteral("/targets/windows/indicatorIcon/ico");
    static const inline QString placement = QStringLiteral("/targets/windows/indicatorIcon/placement");

    static QString data(const char *name) { return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name)); }
    static QByteArray fileBytes(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    // A plate with a mark, w × h px, as a PNG file.
    QString png(const char *name, int w, int h)
    {
        QImage img(w, h, QImage::Format_ARGB32);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(0x00, 0x5E, 0xB7));
        p.setPen(Qt::NoPen);
        const int s = qMin(w, h);
        p.drawRoundedRect(QRectF((w - s) / 2.0, (h - s) / 2.0, s, s), s / 5.0, s / 5.0);
        p.setBrush(Qt::white);
        p.drawEllipse(QRectF((w - s) / 2.0 + s / 4.0, (h - s) / 2.0 + s / 4.0, s / 2.0, s / 2.0));
        p.end();
        const QString path = tmp.filePath(QLatin1String(name));
        img.save(path, "PNG");
        return path;
    }
    // An .ico with these square frames, each a PNG (written here: no CLI needed).
    static QByteArray icoOf(const QList<int> &sizes)
    {
        QList<QByteArray> pngs;
        for (int s : sizes) {
            QImage img(s, s, QImage::Format_ARGB32);
            img.fill(QColor(0x00, 0x5E, 0xB7));
            QByteArray b;
            QBuffer buf(&b);
            buf.open(QIODevice::WriteOnly);
            img.save(&buf, "PNG");
            pngs << b;
        }
        QByteArray out;
        auto u16 = [&out](int v) { out.append(char(v & 0xFF)).append(char((v >> 8) & 0xFF)); };
        auto u32 = [&](qint64 v) { u16(int(v & 0xFFFF)); u16(int((v >> 16) & 0xFFFF)); };
        u16(0); // reserved
        u16(1); // icon
        u16(int(sizes.size()));
        qint64 offset = 6 + 16 * sizes.size();
        for (int i = 0; i < sizes.size(); ++i) {
            out.append(char(sizes[i] >= 256 ? 0 : sizes[i])).append(char(sizes[i] >= 256 ? 0 : sizes[i]));
            out.append(char(0)).append(char(0)); // colours, reserved
            u16(1);  // planes
            u16(32); // bits
            u32(pngs[i].size());
            u32(offset);
            offset += pngs[i].size();
        }
        for (const QByteArray &p : pngs)
            out += p;
        return out;
    }
    bool openFile(const QString &path)
    {
        if (!win->openPath(path))
            return false;
        return win->showPage(QStringLiteral("windows"));
    }
    IndicatorIconSection *section() const { return win->findChild<IndicatorIconSection *>(QStringLiteral("indicatorIcon")); }
    int steps() const { return doc->undoStack()->index(); }
    bool runChoose(const QString &path)
    {
        asker->open = path;
        QSignalSpy done(section(), &IndicatorIconSection::iconRunFinished);
        section()->findChild<QPushButton *>(QStringLiteral("indicatorIconChoose"))->click();
        if (done.isEmpty() && !done.wait(30000))
            return false;
        return done.first().first().toBool();
    }
    std::vector<ReportEntry> iconEntries() const
    {
        std::vector<ReportEntry> out;
        for (const ReportEntry &e : report->entries())
            if (e.source == QLatin1String("icon"))
                out.push_back(e);
        return out;
    }

private slots:
    void initTestCase()
    {
        qApp->setQuitOnLastWindowClosed(false);
        AppSettings::setPersistent(false);
        settings = new AppSettings(this);
        settings->apply();
        doc = new KblDocument(this);
        report = new ReportModel(this);
        schema = new SchemaModel(this);
        cli = new Cli(doc, report, settings, this);
        cli->locate();
        win = new MainWindow(doc, report, schema, cli, settings);
        auto a = std::make_unique<CannedAsker>();
        asker = a.get();
        win->setAsker(std::move(a));
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        if (cli->available()) {
            QProcess p;
            p.start(cli->program(), {QStringLiteral("icon"), QStringLiteral("-h")});
            p.waitForFinished(10000);
            cliIcon = (p.readAllStandardOutput() + p.readAllStandardError()).contains("indicatorIcon");
        }
    }
    void cleanupTestCase() { delete win; }

    // The frame Windows draws at 100, 125, 150 and 200 %, against the guest measurements (kbl-spec
    // targets/windows.md §2.2): frame sizes of the test icon, then the frame measured at each scaling.
    void previewFrameRule_data()
    {
        QTest::addColumn<QList<int>>("sizes");
        QTest::addColumn<QList<int>>("measured"); // 100, 125, 150, 200 %; 0 = not measured
        const QList<int> all{16, 20, 24, 28, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 128, 256};
        QTest::newRow("yakbd set") << QList<int>{16, 20, 24, 28, 32, 40, 48, 56, 64, 80} << QList<int>{32, 48, 48, 64};
        QTest::newRow("multi") << all << QList<int>{32, 48, 48, 256};
        QTest::newRow("s16") << QList<int>{16} << QList<int>{16, 16, 16, 16};
        QTest::newRow("s48") << QList<int>{48} << QList<int>{48, 48, 48, 48};
        QTest::newRow("s256") << QList<int>{256} << QList<int>{256, 256, 256, 256};
        QTest::newRow("m16-32") << QList<int>{16, 32} << QList<int>{32, 32, 32, 32};
        QTest::newRow("R1") << QList<int>{16, 20, 24, 32, 40, 48, 64} << QList<int>{32, 48, 48, 64};
        QTest::newRow("R2") << QList<int>{16, 20, 24, 32, 40, 48, 64, 256} << QList<int>{32, 48, 48, 256};
        QTest::newRow("R3") << QList<int>{16, 20, 24, 32, 40, 48} << QList<int>{32, 48, 48, 48};
        QTest::newRow("R4") << QList<int>{16, 24, 32, 48, 256} << QList<int>{32, 48, 48, 256};
        QTest::newRow("R5") << QList<int>{32, 40, 48, 56, 64, 80} << QList<int>{32, 48, 48, 64};
        QTest::newRow("R6") << QList<int>{16, 20, 24, 28, 32, 40} << QList<int>{32, 40, 40, 40};
        QTest::newRow("R8") << QList<int>{16, 32, 48, 64, 96, 128, 256} << QList<int>{32, 48, 48, 256};
        QTest::newRow("m-ime") << QList<int>{16, 20, 24, 32, 40, 48} << QList<int>{0, 48, 0, 0};
        QTest::newRow("m-no48") << QList<int>{16, 20, 24, 28, 30, 32, 36, 40, 60, 64, 72, 80, 96, 128, 256} << QList<int>{0, 40, 0, 0};
        QTest::newRow("m-no40-48") << QList<int>{16, 20, 24, 28, 30, 32, 36, 60, 64, 72, 80, 96, 128, 256} << QList<int>{0, 36, 0, 0};
        QTest::newRow("m20-40") << QList<int>{20, 40} << QList<int>{0, 40, 0, 0};
        QTest::newRow("m-std") << QList<int>{16, 24, 32, 48, 256} << QList<int>{0, 48, 0, 0};
    }
    void previewFrameRule()
    {
        QFETCH(QList<int>, sizes);
        QFETCH(QList<int>, measured);
        const int scalings[] = {100, 125, 150, 200};
        for (int k = 0; k < 4; ++k) {
            if (!measured[k])
                continue;
            const int i = IndicatorIconSection::previewFrame(sizes, scalings[k]);
            QVERIFY(i >= 0);
            QCOMPARE(sizes[i], measured[k]);
        }
        QCOMPARE(IndicatorIconSection::previewFrame({}, 100), -1);
    }

    // The section is its own group on the Windows page, below the generated fields, which do not show the member.
    void sectionOnWindowsPage()
    {
        QVERIFY(openFile(data("indicator-icon.kbl.json")));
        QVERIFY(section());
        QVERIFY(!win->findChild<QWidget *>(ico)); // no generated field for it
        QVERIFY(!win->findChild<QWidget *>(QStringLiteral("/targets/windows/indicatorIcon")));
        QCOMPARE(section()->title(), QStringLiteral("Taskbar icon"));
        // A Problems-panel pointer to it focuses the section.
        doc->navigate(ico);
        QTRY_VERIFY(section()->isAncestorOf(QApplication::focusWidget()));
        // Keyboard: every control has an accessible name and takes the focus by Tab.
        for (const char *name : {"indicatorIconChoose", "indicatorIconSave", "indicatorIconRemove"}) {
            auto *b = section()->findChild<QPushButton *>(QLatin1String(name));
            QVERIFY(b && !b->accessibleName().isEmpty() && (b->focusPolicy() & Qt::TabFocus));
        }
        auto *combo = section()->findChild<QComboBox *>(placement);
        QVERIFY(combo && combo->accessibleName() == QStringLiteral("Placement") && (combo->focusPolicy() & Qt::TabFocus));
        // The app-wide wheel guard: the wheel over the dropdown does not change the placement.
        ui::installWheelGuard(qApp);
        const int index = combo->currentIndex();
        const QPoint at = combo->rect().center();
        QWheelEvent wheel(at, combo->mapToGlobal(at), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(combo, &wheel);
        QCOMPARE(combo->currentIndex(), index);
    }

    // The preview draws, at each scaling, the frame Windows picks: 32, 48, 48 and 64 of yakbd's set.
    void previewFrames()
    {
        QVERIFY(openFile(data("indicator-icon.kbl.json")));
        auto *preview = section()->findChild<QWidget *>(QStringLiteral("indicatorIconPreview"));
        QVERIFY(preview && preview->isVisible());
        QCOMPARE(preview->property("frames").toList(), (QVariantList{32, 48, 48, 64}));
        QVERIFY(preview->accessibleDescription().contains(QStringLiteral("the 32 px frame drawn at 16 px")));
        // An icon with only 16 and 32: 32 everywhere (a Qt-written .ico, set directly).
        const QByteArray two = icoOf({16, 32});
        QVERIFY(!two.isEmpty());
        doc->setValueAt(ico, QString::fromLatin1(two.toBase64()));
        QCOMPARE(preview->property("frames").toList(), (QVariantList{32, 32, 32, 32}));
        // No icon: the preview gives way to a line.
        doc->removeAt(QStringLiteral("/targets/windows/indicatorIcon"));
        QVERIFY(!preview->isVisible());
        QVERIFY(section()->findChild<QLabel *>(QStringLiteral("indicatorIconEmpty"))->isVisible());
        for (const char *name : {"indicatorIconSave", "indicatorIconRemove"})
            QVERIFY(!section()->findChild<QPushButton *>(QLatin1String(name))->isEnabled());
        QVERIFY(!section()->findChild<QComboBox *>(placement)->isEnabled());
    }

    // Placement: "file" is written, the default "dll" removes the member; each choice is one undo step.
    void placementDefaultRemoves()
    {
        QVERIFY(openFile(data("indicator-icon.kbl.json")));
        auto *combo = section()->findChild<QComboBox *>(placement);
        QCOMPARE(combo->currentData().toString(), QStringLiteral("file"));
        const int before = steps();
        combo->setCurrentIndex(0);
        emit combo->activated(0);
        QVERIFY(!doc->exists(placement));
        QVERIFY(doc->exists(ico));
        QCOMPARE(steps(), before + 1);
        combo->setCurrentIndex(1);
        emit combo->activated(1);
        QCOMPARE(doc->valueAt(placement).toString(), QStringLiteral("file"));
        QCOMPARE(steps(), before + 2);
        doc->undo();
        QVERIFY(!doc->exists(placement));
        QCOMPARE(combo->currentIndex(), 0);
    }

    // Save icon as writes the .ico the file holds; Remove takes indicatorIcon out and leaves "kbl" as it is.
    void saveAndRemove()
    {
        QVERIFY(openFile(data("indicator-icon.kbl.json")));
        const QByteArray bytes = QByteArray::fromBase64(doc->valueAt(ico).toString().toLatin1());
        asker->save = tmp.filePath(QStringLiteral("saved.ico"));
        section()->findChild<QPushButton *>(QStringLiteral("indicatorIconSave"))->click();
        QCOMPARE(fileBytes(asker->save), bytes);
        const int before = steps();
        section()->findChild<QPushButton *>(QStringLiteral("indicatorIconRemove"))->click();
        QVERIFY(!doc->exists(QStringLiteral("/targets/windows/indicatorIcon")));
        QVERIFY(doc->exists(QStringLiteral("/targets/windows/registration")));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.5"));
        QCOMPARE(steps(), before + 1);
    }

    // Only .png and .ico: the dialog offers those alone, and another file (typed into the dialog, dropped) is refused
    // with one line, changing nothing.
    void otherTypesRefused()
    {
        QVERIFY(openFile(data("minimal-qwerty.kbl.json")));
        const QByteArray original = doc->bytes();
        QVERIFY(!runChoose(png("plate.bmp", 64, 64)));
        QCOMPARE(asker->openFilters.size(), 1);
        QVERIFY(asker->openFilters.front().contains(QStringLiteral("(*.png *.ico)")));
        QVERIFY(section()->message().contains(QStringLiteral("not a .png or .ico file")));
        QCOMPARE(doc->bytes(), original);
        QCOMPARE(steps(), 0);
        // A drop of another type: the same line.
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(tmp.filePath(QStringLiteral("notes.txt")))});
        QSignalSpy done(section(), &IndicatorIconSection::iconRunFinished);
        QDragEnterEvent enter(QPoint(5, 5), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(section(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(5, 5), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(section(), &drop);
        QCOMPARE(done.size(), 1);
        QVERIFY(section()->message().contains(QStringLiteral("notes.txt is not a .png or .ico file")));
        QCOMPARE(doc->bytes(), original);
    }

    // A PNG in a 0.4 file: the CLI's icon, "kbl" and "$schema" raised to 0.5, one undo step that undoes to the same
    // bytes; the CLI's warnings (not square, small) in the section and the Problems panel while the icon is the one
    // they are about, also after a check.
    void choosePngRaisesTo05()
    {
        if (!cliIcon)
            QSKIP("this yakbd has no `icon` command (yakbd 0.8.0 and later)");
        QVERIFY(openFile(data("minimal-qwerty.kbl.json")));
        const QByteArray original = doc->bytes();
        QVERIFY(runChoose(png("wide.png", 60, 40)));
        QCOMPARE(steps(), 1);
        QCOMPARE(doc->undoText(), QStringLiteral("Set taskbar icon"));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.5"));
        QCOMPARE(doc->valueAt(QStringLiteral("/$schema")).toString(), SchemaModel::schemaIdOf(QStringLiteral("0.5")));
        QCOMPARE(schema->version(), QStringLiteral("0.5"));
        const QByteArray icon = QByteArray::fromBase64(doc->valueAt(ico).toString().toLatin1());
        QVERIFY(icon.startsWith(QByteArray("\0\0\1\0", 4)));
        QVERIFY(!doc->exists(placement)); // the default
        const QString msg = section()->message();
        QVERIFY2(msg.contains(QStringLiteral("format 0.5")), qPrintable(msg));
        QVERIFY2(msg.count(QStringLiteral("Warning: ")) == 2, qPrintable(msg));
        std::vector<ReportEntry> entries = iconEntries();
        QCOMPARE(int(entries.size()), 2);
        QStringList kinds;
        for (const ReportEntry &e : entries) {
            kinds << e.kind;
            QCOMPARE(e.pointer, ico);
            QCOMPARE(e.severity, QStringLiteral("warning"));
        }
        kinds.sort();
        QCOMPARE(kinds, (QStringList{QStringLiteral("icon.notSquare"), QStringLiteral("icon.small")}));
        QTest::qWait(100); // laid out with the message
        section()->grab().save(QDir::current().filePath(QStringLiteral("taskbar-icon-warnings.png"))); // for a look
        // A check of the file keeps them (validate does not report what the conversion did).
        QTRY_VERIFY(!cli->busy());
        QVERIFY(cli->validate());
        QVERIFY(cli->waitForFinished());
        QCOMPARE(int(iconEntries().size()), 2);
        QCOMPARE(report->errorCount(), 0);
        // Undo: the bytes as opened, no warnings; redo brings both back.
        doc->undo();
        QCOMPARE(doc->bytes(), original);
        QCOMPARE(schema->version(), QStringLiteral("0.4"));
        QVERIFY(iconEntries().empty());
        QVERIFY(!section()->message().contains(QStringLiteral("Warning")));
        doc->redo();
        QCOMPARE(int(iconEntries().size()), 2);
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.5"));
        // Remove keeps 0.5 and drops the warnings.
        section()->findChild<QPushButton *>(QStringLiteral("indicatorIconRemove"))->click();
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.5"));
        QVERIFY(iconEntries().empty());
    }

    // An .ico is kept byte for byte; a file that already has an icon keeps its placement; a 0.5 file is not raised.
    void icoKept()
    {
        if (!cliIcon)
            QSKIP("this yakbd has no `icon` command (yakbd 0.8.0 and later)");
        QVERIFY(openFile(data("indicator-icon.kbl.json")));
        const QByteArray two = icoOf({16, 32, 48});
        const QString path = tmp.filePath(QStringLiteral("three.ico"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(two) == two.size());
        f.close();
        QVERIFY(runChoose(path));
        QCOMPARE(QByteArray::fromBase64(doc->valueAt(ico).toString().toLatin1()), two);
        QCOMPARE(doc->valueAt(placement).toString(), QStringLiteral("file"));
        QCOMPARE(steps(), 1);
        QVERIFY(!section()->message().contains(QStringLiteral("format 0.5")));
        // The CLI warns about the sizes the .ico lacks.
        bool sizes = false;
        for (const ReportEntry &e : iconEntries())
            sizes = sizes || e.kind == QLatin1String("icon.sizesMissing");
        QVERIFY(sizes);
    }

    // A yakbd without the `icon` command (before 0.8.0): the section says what it needs, nothing changes.
    void olderCliSaysSo()
    {
        if (cliIcon || !cli->available())
            QSKIP("this yakbd has the `icon` command");
        QVERIFY(openFile(data("minimal-qwerty.kbl.json")));
        const QByteArray original = doc->bytes();
        QVERIFY(!runChoose(png("plate.png", 96, 96)));
        QVERIFY2(section()->message().contains(QStringLiteral("needs yakbd 0.8.0 or later")), qPrintable(section()->message()));
        QCOMPARE(doc->bytes(), original);
    }

    // A file the CLI cannot read: its error in the section, nothing changes.
    void cliErrorChangesNothing()
    {
        if (!cliIcon)
            QSKIP("this yakbd has no `icon` command (yakbd 0.8.0 and later)");
        QVERIFY(openFile(data("minimal-qwerty.kbl.json")));
        const QByteArray original = doc->bytes();
        const QString path = tmp.filePath(QStringLiteral("broken.png"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("not an image") > 0);
        f.close();
        QVERIFY(!runChoose(path));
        QCOMPARE(doc->bytes(), original);
        QCOMPARE(steps(), 0);
        QVERIFY2(section()->message().startsWith(QStringLiteral("broken.png was not used: ")), qPrintable(section()->message()));
        QVERIFY(iconEntries().empty());
    }
};

QTEST_MAIN(TestIcon)
#include "tst_icon.moc"
