// The generated forms (Metadata, Behaviour, the target pages), the JSON page and the Dead Keys page, driven through
// the main window with the keyboard as a person would, and checked against the document.
#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/asker.h"
#include "ui/mainwindow.h"
#include "ui/page.h"
#include "ui/pages/deadkeyspage.h"
#include "ui/pages/formpage.h"
#include "ui/pages/jsonpage.h"

#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QStyle>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>

using namespace kbl;

// Every question is answered "discard" or "cancel": these tests never save.
class QuietAsker : public Asker
{
public:
    void unsaved(QWidget *, const QString &, std::function<void(Unsaved)> done) override { done(Unsaved::Discard); }
    void openFile(QWidget *, const QString &, const QString &, const QStringList &, PathDone done) override { done({}); }
    void saveFile(QWidget *, const QString &, const QString &, const QStringList &, const QString &,
                  PathDone done) override
    {
        done({});
    }
    void folder(QWidget *, const QString &, const QString &, PathDone done) override { done({}); }
    void error(QWidget *, const QString &) override {}
};

class TestForms : public QObject
{
    Q_OBJECT

    AppSettings *settings = nullptr;
    KblDocument *doc = nullptr;
    ReportModel *report = nullptr;
    SchemaModel *schema = nullptr;
    Cli *cli = nullptr;
    MainWindow *win = nullptr;

    static QString data(const char *name)
    {
        return QDir(qEnvironmentVariable("YAKBD_TESTDATA")).filePath(QLatin1String(name));
    }
    static QWidget *focused() { return QApplication::focusWidget(); }
    int steps() const { return doc->undoStack()->index(); }
    bool open(const char *name)
    {
        if (!win->openPath(data(name)))
            return false;
        win->activateWindow();
        return QTest::qWaitForWindowActive(win);
    }
    template<typename T> T *page(const char *key) const { return qobject_cast<T *>(win->pageIfCreated(QLatin1String(key))); }

private slots:
    void initTestCase()
    {
        qApp->setQuitOnLastWindowClosed(false);
        AppSettings::setPersistent(false);
        settings = new AppSettings(this);
        settings->setStyleName(qApp->style()->name());
        settings->apply();
        doc = new KblDocument(this);
        report = new ReportModel(this);
        schema = new SchemaModel(this);
        cli = new Cli(doc, report, settings, this);
        win = new MainWindow(doc, report, schema, cli, settings);
        win->setAsker(std::make_unique<QuietAsker>());
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
    }
    void cleanupTestCase() { delete win; }

    // A pointer opens its form page with the field focused; typing and leaving the field changes the document as
    // one undo step.
    void generatedForm()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        const QString ptr = QStringLiteral("/metadata/name");
        doc->navigate(ptr);
        QCOMPARE(win->currentPageKey(), QStringLiteral("metadata"));
        auto *p = page<FormPage>("metadata");
        QVERIFY(p);
        QCOMPARE(p->selected(), ptr);
        QTRY_VERIFY(focused() && focused()->objectName() == ptr);
        const QString before = doc->valueAt(ptr).toString();
        QVERIFY(!before.isEmpty());
        QCOMPARE(qobject_cast<QLineEdit *>(focused())->text(), before);
        const int n = steps();
        QTest::keyClick(focused(), Qt::Key_End);
        QTest::keyClick(focused(), Qt::Key_Exclam);
        QTest::keyClick(focused(), Qt::Key_Tab);
        QCOMPARE(doc->valueAt(ptr).toString(), before + QLatin1Char('!'));
        QCOMPARE(steps(), n + 1);
        doc->undo();
        QCOMPARE(doc->valueAt(ptr).toString(), before);
        QCOMPARE(p->findChild<QLineEdit *>(ptr)->text(), before); // the form follows undo
    }

    // The first macOS value typed into a file without targets.macos is one undo step, keeps the file's format version
    // and keeps the focus in the field.
    void firstValueKeepsFocus()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.4"));
        const QString ptr = QStringLiteral("/targets/macos/layoutName");
        QVERIFY(!doc->exists(QStringLiteral("/targets/macos")));
        doc->navigate(ptr);
        QCOMPARE(win->currentPageKey(), QStringLiteral("macos"));
        QTRY_VERIFY(focused() && focused()->objectName() == ptr);
        QPointer<QWidget> field = focused();
        const int n = steps();
        QTest::keyClicks(field, QStringLiteral("Demo"));
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(doc->formatVersion(), QStringLiteral("0.4"));
        QCOMPARE(doc->valueAt(ptr).toString(), QStringLiteral("Demo"));
        QCOMPARE(steps(), n + 1);
        QTest::qWait(100);
        QVERIFY(field);
        QCOMPARE(focused(), field.data());
        doc->undo();
        QVERIFY(!doc->exists(ptr));
    }

    // An empty field is absent from the file (the default applies), never an empty value; "Not set" in a choice
    // removes the member.
    void absentVsEmpty()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        const QString ptr = QStringLiteral("/metadata/name");
        doc->navigate(ptr);
        QTRY_VERIFY(focused() && focused()->objectName() == ptr);
        auto *edit = qobject_cast<QLineEdit *>(focused());
        QTest::keyClick(edit, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(edit, Qt::Key_Delete);
        QTest::keyClick(edit, Qt::Key_Tab);
        QVERIFY(!doc->exists(ptr));
        QVERIFY(edit->text().isEmpty());
        QVERIFY(!edit->placeholderText().isEmpty());
        doc->undo();
        QVERIFY(doc->exists(ptr));

        // A yes/no field of Behaviour the file does not set: "Not set" shown; Yes writes true; Not set removes it.
        QVERIFY(win->showPage(QStringLiteral("settings")));
        auto *p = page<FormPage>("settings");
        QVERIFY(p);
        QComboBox *combo = nullptr;
        for (auto *c : p->findChildren<QComboBox *>())
            if (c->objectName().startsWith(QLatin1String("/settings/")) && c->count() == 3
                && c->itemText(1) == QLatin1String("Yes (true)") && !doc->exists(c->objectName()))
                combo = c;
        QVERIFY2(combo, "Behaviour has a yes/no field the file does not set");
        const QString cptr = combo->objectName();
        QCOMPARE(combo->currentIndex(), 0);
        combo->setFocus();
        const int n = steps();
        QTest::keyClick(combo, Qt::Key_Down); // a closed combo box changes its choice with the arrow keys
        QTRY_COMPARE(doc->valueAt(cptr), QVariant(true));
        QCOMPARE(steps(), n + 1);
        QTest::keyClick(combo, Qt::Key_Up);
        QTRY_VERIFY(!doc->exists(cptr));
        QCOMPARE(steps(), n + 2);
        doc->undo();
        doc->undo();
        QVERIFY(!doc->dirty());
    }

    // Each commit is one undo step; leaving a field without a change adds none; undo restores the field's text.
    void oneUndoStepPerCommit()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        const QString ptr = QStringLiteral("/metadata/name");
        doc->navigate(ptr);
        QTRY_VERIFY(focused() && focused()->objectName() == ptr);
        auto *edit = qobject_cast<QLineEdit *>(focused());
        const int n = steps();
        QTest::keyClick(edit, Qt::Key_Tab); // no change
        QCOMPARE(steps(), n);
        edit->setFocus();
        QTest::keyClick(edit, Qt::Key_End);
        QTest::keyClicks(edit, QStringLiteral(" two"));
        QCOMPARE(steps(), n); // typing alone commits nothing
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(steps(), n + 1);
        QVERIFY(doc->valueAt(ptr).toString().endsWith(QLatin1String(" two")));
        QTest::keyClick(edit, Qt::Key_Return); // the same text again
        QCOMPARE(steps(), n + 1);
        doc->undo();
        QVERIFY(!edit->text().endsWith(QLatin1String(" two")));
        QVERIFY(!doc->dirty());
    }

    // A form's "Edit as JSON" opens the JSON page at that part; Apply is one undo step; bad JSON shows its error.
    void jsonPage()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        QVERIFY(win->showPage(QStringLiteral("metadata")));
        const QString ptr = QStringLiteral("/metadata/authors");
        QPushButton *link = page<FormPage>("metadata")->findChild<QPushButton *>(ptr);
        QVERIFY2(link, "authors (an array of objects) links to the JSON page");
        QTest::mouseClick(link, Qt::LeftButton);
        QCOMPARE(win->currentPageKey(), QStringLiteral("json"));
        auto *p = page<JsonPage>("json");
        QCOMPARE(p->pointer(), ptr);
        auto *text = p->findChild<QPlainTextEdit *>(QStringLiteral("jsonText"));
        QCOMPARE(text->toPlainText(), doc->jsonAt(ptr));
        auto *apply = p->findChild<QPushButton *>(QStringLiteral("jsonApply"));
        QVERIFY(!apply->isEnabled());
        text->setPlainText(QStringLiteral("[ {\"name\": \"Someone\"} ]"));
        QVERIFY(apply->isEnabled());
        const int n = steps();
        QTest::mouseClick(apply, Qt::LeftButton);
        QCOMPARE(steps(), n + 1);
        QCOMPARE(doc->valueAt(ptr + QStringLiteral("/0/name")).toString(), QStringLiteral("Someone"));
        QCOMPARE(text->toPlainText(), doc->jsonAt(ptr));
        text->setPlainText(QStringLiteral("[ oops"));
        QTest::mouseClick(apply, Qt::LeftButton);
        QCOMPARE(steps(), n + 1);
        QVERIFY(!p->findChild<QLabel *>(QStringLiteral("jsonError"))->text().isEmpty());
        doc->undo();
        QVERIFY(!doc->dirty());
    }

    // A pointer into a dead key's compositions selects the dead key and the entry.
    void deadKeysPage()
    {
        QVERIFY(open("latin-altgr-deadkeys.kbl.json"));
        doc->navigate(QStringLiteral("/deadKeys/grave/entries/1"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("deadkeys"));
        auto *p = page<DeadKeysPage>("deadkeys");
        QVERIFY(p);
        QCOMPARE(p->current(), QStringLiteral("grave"));
        QCOMPARE(p->focusEntry(), 1);
        auto *table = p->findChild<QTableWidget *>(QStringLiteral("deadKeyEntries"));
        QCOMPARE(table->rowCount(), int(doc->deadKeyEntries(QStringLiteral("grave")).size()));
        QVERIFY(table->rowCount() > 1);
        QCOMPARE(table->currentRow(), 1);
        QTRY_COMPARE(focused(), static_cast<QWidget *>(table));
    }

    // Editing a composition's result in the table, adding and removing one: one undo step each.
    void deadKeyEntryEditUndo()
    {
        QVERIFY(open("latin-altgr-deadkeys.kbl.json"));
        const QString id = QStringLiteral("grave");
        doc->navigate(QStringLiteral("/deadKeys/grave/entries/0"));
        auto *p = page<DeadKeysPage>("deadkeys");
        auto *table = p->findChild<QTableWidget *>(QStringLiteral("deadKeyEntries"));
        const QVariantList before = doc->deadKeyEntries(id);
        const QString base = before[0].toMap().value(QStringLiteral("base")).toString();
        const int n = steps();

        table->setFocus();
        table->setCurrentCell(0, 1);
        QTest::keyClick(table, Qt::Key_X); // typing starts editing the cell
        QTRY_VERIFY(qobject_cast<QLineEdit *>(focused()));
        QTest::keyClick(focused(), Qt::Key_Return);
        QTRY_COMPARE(doc->deadKeyEntries(id)[0].toMap().value(QStringLiteral("result")).toString(), QStringLiteral("x"));
        QCOMPARE(doc->deadKeyEntries(id)[0].toMap().value(QStringLiteral("base")).toString(), base);
        QCOMPARE(steps(), n + 1);
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("x"));
        doc->undo();
        QCOMPARE(doc->deadKeyEntries(id), before);
        QCOMPARE(table->item(0, 1)->text(), before[0].toMap().value(QStringLiteral("result")).toString());

        auto *newBase = p->findChild<QLineEdit *>(QStringLiteral("newEntryBase"));
        auto *newResult = p->findChild<QLineEdit *>(QStringLiteral("newEntryResult"));
        newBase->setFocus();
        QTest::keyClicks(newBase, QStringLiteral("q"));
        QTest::keyClick(newBase, Qt::Key_Return);
        QCOMPARE(focused(), static_cast<QWidget *>(newResult));
        newResult->insert(QStringLiteral("ǫ")); // QTest types ASCII only
        QTest::keyClick(newResult, Qt::Key_Return);
        QCOMPARE(doc->deadKeyEntries(id).size(), before.size() + 1);
        QCOMPARE(table->rowCount(), int(before.size()) + 1);
        QCOMPARE(steps(), n + 1);

        table->setFocus();
        table->setCurrentCell(table->rowCount() - 1, 0);
        QTest::keyClick(table, Qt::Key_Delete);
        QCOMPARE(doc->deadKeyEntries(id), before);
        QCOMPARE(steps(), n + 2);
        doc->undo();
        doc->undo();
        QCOMPARE(doc->deadKeyEntries(id), before);
        QVERIFY(!doc->dirty());
    }

    // Pages outlive a document: after opening another file they show that file.
    // A field with known values (the tests' made-up list) is an editable combo: its items say what each value is,
    // typing part of a label is not rejected and finds the item, a choice writes the value alone as one undo step,
    // and the label of the value in the field shows under it ("not in the list" for another valid value). A closed
    // list shows the labels beside its values.
    void knownValues()
    {
        QFile tf(data("known-values-test.json"));
        QVERIFY(tf.open(QIODevice::ReadOnly));
        QVERIFY(schema->loadKnownValues(tf.readAll()));
        auto restore = qScopeGuard([this] {
            QFile k(QStringLiteral(":/yakbd/schema/0.4/kbl.known-values.json"));
            if (k.open(QIODevice::ReadOnly))
                schema->loadKnownValues(k.readAll());
        });
        QVERIFY(open("minimal-qwerty.kbl.json"));
        const QString ptr = QStringLiteral("/targets/windows/registration/langId");
        doc->removeAt(ptr);
        QVERIFY(!doc->exists(ptr));
        doc->navigate(ptr);
        QCOMPARE(win->currentPageKey(), QStringLiteral("windows"));
        QTRY_VERIFY(focused() && focused()->objectName() == ptr);
        auto *combo = qobject_cast<QComboBox *>(focused());
        QVERIFY(combo && combo->isEditable());
        QLineEdit *edit = combo->lineEdit();
        auto *hint = win->findChild<QLabel *>(ptr + QStringLiteral("#knownLabel"));
        QVERIFY(edit && hint);
        QCOMPARE(edit->objectName(), ptr + QStringLiteral("#text"));
        QCOMPARE(combo->count(), 3);
        QCOMPARE(combo->itemText(1), QStringLiteral("0A02")); // what the line edit gets
        QCOMPARE(combo->model()->index(1, 0).data().toString(), QStringLiteral("0A02 — Second test language"));
        QVERIFY(edit->text().isEmpty());
        QVERIFY(hint->isHidden());

        // A search by label: kept while typed, never committed, and the completer offers the item as its value.
        const int n = steps();
        QTest::keyClicks(edit, QStringLiteral("seCOND"));
        QCOMPARE(edit->text(), QStringLiteral("seCOND"));
        QVERIFY(!edit->hasAcceptableInput());
        QCompleter *completer = edit->completer();
        QVERIFY(completer);
        QCOMPARE(completer->completionCount(), 1);
        QVERIFY(completer->setCurrentRow(0));
        QCOMPARE(completer->currentCompletion(), QStringLiteral("0A02"));
        QTest::keyClicks(edit, QStringLiteral("xyz")); // nothing is called that: the pattern rejects it
        QCOMPARE(edit->text(), QStringLiteral("seCOND"));
        emit completer->activated(completer->currentCompletion());
        QCOMPARE(edit->text(), QStringLiteral("0A02"));
        QCOMPARE(doc->valueAt(ptr).toString(), QStringLiteral("0A02"));
        QCOMPARE(steps(), n + 1);
        QCOMPARE(hint->text(), QStringLiteral("Second test language"));
        QVERIFY(!hint->isHidden());
        QTest::keyClick(combo, Qt::Key_Tab); // leaving the field commits nothing more
        QCOMPARE(steps(), n + 1);

        // A choice in the list: the value alone, one step.
        combo->setCurrentIndex(0);
        emit combo->activated(0);
        QCOMPARE(edit->text(), QStringLiteral("0A01"));
        QCOMPARE(doc->valueAt(ptr).toString(), QStringLiteral("0A01"));
        QCOMPARE(steps(), n + 2);

        // Typed values: the label follows the text (either case), a valid value the list lacks says so.
        edit->setFocus();
        edit->selectAll();
        QTest::keyClicks(edit, QStringLiteral("0a02"));
        QCOMPARE(hint->text(), QStringLiteral("Second test language"));
        edit->selectAll();
        QTest::keyClicks(edit, QStringLiteral("0B07"));
        QCOMPARE(hint->text(), QStringLiteral("not in the list of known values"));
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(doc->valueAt(ptr).toString(), QStringLiteral("0B07"));
        QCOMPARE(steps(), n + 3);
        doc->undo();
        doc->undo();
        doc->undo();
        QVERIFY(!doc->exists(ptr));
        QTRY_VERIFY(edit->text().isEmpty());
        QVERIFY(hint->isHidden());

        // An integer list writes a number.
        const QString type = QStringLiteral("/targets/windows/keyboardType/type");
        auto *types = win->findChild<QComboBox *>(type);
        QVERIFY(types);
        QCOMPARE(types->model()->index(1, 0).data().toString(), QStringLiteral("9 — Ninth test type"));
        types->setCurrentIndex(1);
        emit types->activated(1);
        QCOMPARE(doc->typeAt(type), QStringLiteral("number"));
        QCOMPARE(doc->valueAt(type).toInt(), 9);
        QCOMPARE(win->findChild<QLabel *>(type + QStringLiteral("#knownLabel"))->text(), QStringLiteral("Ninth test type"));
        doc->undo();

        // A closed list keeps its values and shows the labels it has.
        doc->navigate(QStringLiteral("/settings/normalization"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); // the rows the new list replaced
        auto *closed = win->findChild<QComboBox *>(QStringLiteral("/settings/normalization"));
        QVERIFY(closed);
        QCOMPARE(closed->itemText(1), QStringLiteral("enabled — Test label for enabled"));
        QCOMPARE(closed->itemText(2), QStringLiteral("disabled"));
        const int before = steps();
        closed->setCurrentIndex(1);
        emit closed->activated(1);
        QCOMPARE(doc->valueAt(QStringLiteral("/settings/normalization")).toString(), QStringLiteral("enabled"));
        QCOMPARE(steps(), before + 1);
        doc->undo();
    }

    // Picking keyboardType.type in a file without keyboardType creates the whole object: the other required member
    // (subType) comes with it, in the same undo step, and the saved file passes the CLI's validate.
    void firstMemberCreatesRequiredSiblings()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        const QString obj = QStringLiteral("/targets/windows/keyboardType");
        const QString type = obj + QStringLiteral("/type");
        QVERIFY(!doc->exists(obj));
        doc->navigate(type);
        QTRY_VERIFY(focused() && focused()->objectName() == type);
        auto *types = qobject_cast<QComboBox *>(focused());
        QVERIFY(types && types->count() > 1);
        const int n = steps();
        types->setCurrentIndex(0);
        emit types->activated(0);
        const int picked = types->model()->index(0, 0).data(Qt::EditRole).toInt();
        QCOMPARE(doc->valueAt(type).toInt(), picked);
        QCOMPARE(doc->typeAt(obj + QStringLiteral("/subType")), QStringLiteral("number"));
        QCOMPARE(doc->valueAt(obj + QStringLiteral("/subType")).toInt(), 0);
        QCOMPARE(doc->keysAt(obj), (QStringList{QStringLiteral("type"), QStringLiteral("subType")}));
        QCOMPARE(steps(), n + 1);

        const QString program = qEnvironmentVariable("YAKBD_CLI");
        if (!program.isEmpty()) {
            QTemporaryDir tmp;
            const QString out = tmp.filePath(QStringLiteral("typed.kbl.json"));
            QFile f(out);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(doc->bytes());
            f.close();
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(program, {QStringLiteral("validate"), QStringLiteral("-target"), QStringLiteral("windows"), out});
            QVERIFY(p.waitForFinished(60000));
            QVERIFY2(p.exitCode() == 0, p.readAll().constData());
        }
        doc->undo();
        QVERIFY(!doc->exists(obj));
    }

    void pagesFollowTheDocument()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        QVERIFY(win->showPage(QStringLiteral("deadkeys")));
        auto *p = page<DeadKeysPage>("deadkeys");
        QVERIFY(p);
        QVERIFY(open("latin-altgr-deadkeys.kbl.json"));
        QVERIFY(doc->deadKeyIds().contains(p->current()));
        QVERIFY(open("minimal-qwerty.kbl.json"));
        QCOMPARE(p->current(), doc->deadKeyIds().value(0));
        auto *name = page<FormPage>("metadata")->findChild<QLineEdit *>(QStringLiteral("/metadata/name"));
        QCOMPARE(name->text(), doc->valueAt(QStringLiteral("/metadata/name")).toString());
        QVERIFY(open("latin-altgr-deadkeys.kbl.json"));
        QCOMPARE(name->text(), doc->valueAt(QStringLiteral("/metadata/name")).toString());
    }
};

QTEST_MAIN(TestForms)
#include "tst_forms.moc"
