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
#include "ui/pages/jsonedit.h"
#include "ui/pages/jsonpage.h"

#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QTextBlock>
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

    // The JSON page at a part of minimal-qwerty, its editor focused.
    JsonEdit *jsonAt(const QString &ptr)
    {
        if (!open("minimal-qwerty.kbl.json") || !win->showPage(QStringLiteral("json")))
            return nullptr;
        auto *p = page<JsonPage>("json");
        p->select(ptr);
        auto *text = p->findChild<JsonEdit *>(QStringLiteral("jsonText"));
        text->setFocus();
        QApplication::processEvents();
        return text;
    }
    void moveTo(JsonEdit *text, int line, int column = -1)
    {
        QTextCursor c(text->document()->findBlockByNumber(line));
        if (column < 0)
            c.movePosition(QTextCursor::EndOfBlock);
        else
            c.setPosition(c.position() + column);
        text->setTextCursor(c);
    }
    static int lineOf(JsonEdit *text, const QString &start)
    {
        for (QTextBlock b = text->document()->begin(); b.isValid(); b = b.next())
            if (b.text().startsWith(start))
                return b.blockNumber();
        return -1;
    }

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

    // An output the file does not add has no page: its pointer shows on the JSON page. Added ({}), its page shows; the
    // first value typed is one undo step and keeps the focus in the field; undoing it leaves the output added.
    void firstValueKeepsFocus()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        const QString ptr = QStringLiteral("/targets/macos/layoutName");
        QVERIFY(!doc->exists(QStringLiteral("/targets/macos")));
        doc->navigate(ptr);
        QCOMPARE(win->currentPageKey(), QStringLiteral("json"));
        win->addTarget(QStringLiteral("macos"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("macos"));
        doc->navigate(ptr);
        QCOMPARE(win->currentPageKey(), QStringLiteral("macos"));
        QTRY_VERIFY(focused() && focused()->objectName() == ptr);
        QPointer<QWidget> field = focused();
        const int n = steps();
        QTest::keyClicks(field, QStringLiteral("Demo"));
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(doc->valueAt(ptr).toString(), QStringLiteral("Demo"));
        QCOMPARE(steps(), n + 1);
        QTest::qWait(100);
        QVERIFY(field);
        QCOMPARE(focused(), field.data());
        // Cleared, the field is absent and the output stays added.
        QTest::keyClick(field, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(field, Qt::Key_Delete);
        QTest::keyClick(field, Qt::Key_Return);
        QVERIFY(!doc->exists(ptr));
        QCOMPARE(doc->jsonAt(QStringLiteral("/targets/macos")), QStringLiteral("{}"));
        doc->undo();
        doc->undo();
        QVERIFY(!doc->exists(ptr));
        QVERIFY(doc->exists(QStringLiteral("/targets/macos")));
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
        auto *text = p->findChild<JsonEdit *>(QStringLiteral("jsonText"));
        QCOMPARE(text->json(), doc->jsonAt(ptr));
        auto *apply = p->findChild<QPushButton *>(QStringLiteral("jsonApply"));
        QVERIFY(!apply->isEnabled());
        text->setJson(QStringLiteral("[ {\"name\": \"Someone\"} ]"));
        QVERIFY(apply->isEnabled());
        const int n = steps();
        QTest::mouseClick(apply, Qt::LeftButton);
        QCOMPARE(steps(), n + 1);
        QCOMPARE(doc->valueAt(ptr + QStringLiteral("/0/name")).toString(), QStringLiteral("Someone"));
        QCOMPARE(text->json(), doc->jsonAt(ptr));
        text->setJson(QStringLiteral("[ oops"));
        QTest::mouseClick(apply, Qt::LeftButton);
        QCOMPARE(steps(), n + 1);
        QVERIFY(!p->findChild<QLabel *>(QStringLiteral("jsonError"))->text().isEmpty());
        doc->undo();
        QVERIFY(!doc->dirty());
    }

    // The Address field: a JSON Pointer with or without "/", or dotted; it shows the dotted form after Show.
    void jsonAddresses_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("pointer");
        QTest::addColumn<QString>("shown");
        QTest::newRow("pointer") << "/metadata/authors" << "/metadata/authors" << "metadata.authors";
        QTest::newRow("without the slash") << "metadata/authors/0" << "/metadata/authors/0" << "metadata.authors.0";
        QTest::newRow("dotted") << "hardware.layers.1" << "/hardware/layers/1" << "hardware.layers.1";
        QTest::newRow("escape") << "positions~1x" << "/positions~1x" << "/positions~1x";
        QTest::newRow("whole file") << "/" << "" << "";
        QTest::newRow("nothing there yet") << "metadata.homepage" << "/metadata/homepage" << "metadata.homepage";
    }
    void jsonAddresses()
    {
        QFETCH(QString, typed);
        QFETCH(QString, pointer);
        QFETCH(QString, shown);
        QVERIFY(open("minimal-qwerty.kbl.json"));
        QVERIFY(win->showPage(QStringLiteral("json")));
        auto *p = page<JsonPage>("json");
        auto *field = p->findChild<QLineEdit *>(QStringLiteral("jsonPointer"));
        QCOMPARE(field->accessibleName(), QStringLiteral("Address"));
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, typed);
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(p->pointer(), pointer);
        QCOMPARE(field->text(), shown);
        auto *text = p->findChild<JsonEdit *>(QStringLiteral("jsonText"));
        QCOMPARE(text->json(), doc->jsonAt(pointer));
        QCOMPARE(text->isReadOnly(), pointer.isEmpty());
        QCOMPARE(p->findChild<QLabel *>(QStringLiteral("jsonMissing"))->isVisibleTo(p),
                 !pointer.isEmpty() && !doc->exists(pointer));
    }

    // Links from other pages and the Problems panel are JSON Pointers and keep working; the field shows the address.
    void jsonLinks()
    {
        QVERIFY(open("minimal-qwerty.kbl.json"));
        doc->navigate(QStringLiteral("/json-view/hardware/layers/0/bindings"));
        QCOMPARE(win->currentPageKey(), QStringLiteral("json"));
        auto *p = page<JsonPage>("json");
        QCOMPARE(p->pointer(), QStringLiteral("/hardware/layers/0/bindings"));
        QCOMPARE(p->findChild<QLineEdit *>(QStringLiteral("jsonPointer"))->text(),
                 QStringLiteral("hardware.layers.0.bindings"));
        win->showPage(QStringLiteral("metadata"));
        doc->navigate(QStringLiteral("/kbl")); // a place no other page shows
        QCOMPARE(win->currentPageKey(), QStringLiteral("json"));
        QCOMPARE(p->pointer(), QStringLiteral("/kbl"));
    }

    // Indentation is drawn, not text: no line holds leading white space, deeper lines start further right, Home
    // goes to the first character, a click in the indentation lands there, typed spaces there are dropped.
    void jsonIndentation()
    {
        JsonEdit *text = jsonAt(QStringLiteral("/hardware/layers/0"));
        QVERIFY(text);
        const QString ptr = QStringLiteral("/hardware/layers/0");
        QCOMPARE(text->json(), doc->jsonAt(ptr));
        for (const QString &line : text->toPlainText().split(QLatin1Char('\n')))
            QVERIFY2(line.isEmpty() || !line[0].isSpace(), qPrintable(line));
        const int deep = lineOf(text, QStringLiteral("\"KeyA\""));
        QVERIFY(deep > 0);
        QCOMPARE(text->depth(deep), 2);
        moveTo(text, 0, 0);
        const int x0 = text->cursorRect().x();
        moveTo(text, deep);
        QTest::keyClick(text, Qt::Key_Home);
        QCOMPARE(text->textCursor().positionInBlock(), 0);
        const QRect r = text->cursorRect();
        QVERIFY2(qAbs(r.x() - x0 - qRound(2 * text->indentUnit())) <= 1, qPrintable(QString::number(r.x() - x0)));
        // A click in the indentation puts the cursor at the line's first character.
        moveTo(text, deep - 1);
        QTest::mouseClick(text->viewport(), Qt::LeftButton, {}, QPoint(x0 + 2, r.center().y()));
        QCOMPARE(text->textCursor().blockNumber(), deep);
        QCOMPARE(text->textCursor().positionInBlock(), 0);
        // Space and Tab at the start of a line type nothing; Left from there goes to the line above.
        QTest::keyClick(text, Qt::Key_Space);
        QVERIFY(!text->document()->isModified() || text->json() == doc->jsonAt(ptr));
        QCOMPARE(text->json(), doc->jsonAt(ptr));
        QTest::keyClick(text, Qt::Key_Left);
        QCOMPARE(text->textCursor().blockNumber(), deep - 1);
        QVERIFY(text->textCursor().atBlockEnd());
        // Deleting a line's first word leaves no leading space; one undo brings both back.
        moveTo(text, deep, 0);
        QTextCursor c = text->textCursor();
        c.insertText(QStringLiteral("x "));
        text->setTextCursor(c);
        moveTo(text, deep, 1);
        QTest::keyClick(text, Qt::Key_Backspace);
        QVERIFY(text->document()->findBlockByNumber(deep).text().startsWith(QLatin1String("\"KeyA\"")));
        text->undo();
        QVERIFY(text->document()->findBlockByNumber(deep).text().startsWith(QLatin1String("x \"KeyA\"")));
        text->undo();
        QCOMPARE(text->json(), doc->jsonAt(ptr));
        // Typing a bracket re-indents the lines after it at once.
        const int below = text->depth(deep + 1);
        moveTo(text, deep);
        QTest::keyClicks(text, QStringLiteral("["));
        QCOMPARE(text->depth(deep + 1), below + 1);
        QTest::keyClick(text, Qt::Key_Backspace);
        QCOMPARE(text->depth(deep + 1), below);
    }

    // Copy gives indented JSON (no ghost lines); Paste drops the pasted lines' leading white space.
    void jsonCopyPaste()
    {
        JsonEdit *text = jsonAt(QStringLiteral("/metadata"));
        QVERIFY(text);
        const QString ptr = QStringLiteral("/metadata");
        text->selectAll();
        text->copy();
        QCOMPARE(QApplication::clipboard()->text(), doc->jsonAt(ptr));
        // A part from the middle of a line keeps no indentation on its first line, the full lines below have it.
        const int authors = lineOf(text, QStringLiteral("\"authors\""));
        QTextCursor c(text->document()->findBlockByNumber(authors));
        c.setPosition(c.position() + 2);
        c.movePosition(QTextCursor::Down, QTextCursor::KeepAnchor);
        c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        text->setTextCursor(c);
        text->copy();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("uthors\": [\n    {"));
        // Paste of indented JSON: no leading white space in the text, the same depths drawn.
        moveTo(text, authors, 0);
        QApplication::clipboard()->setText(QStringLiteral("\"x\": {\n      \"y\": 1\n    },\n"));
        text->paste();
        QCOMPARE(text->document()->findBlockByNumber(authors + 1).text(), QStringLiteral("\"y\": 1"));
        QCOMPARE(text->depth(authors + 1), 2);
        QCOMPARE(text->document()->findBlockByNumber(authors + 3).text(), QStringLiteral("\"authors\": ["));
        // A removed member shows as a ghost line; Copy never contains it.
        text->setJson(doc->jsonAt(ptr));
        const int name = lineOf(text, QStringLiteral("\"name\""));
        QTextCursor d(text->document()->findBlockByNumber(name));
        d.select(QTextCursor::BlockUnderCursor);
        d.removeSelectedText();
        QVERIFY(!text->changes().removed.isEmpty());
        text->selectAll();
        text->copy();
        QVERIFY(!QApplication::clipboard()->text().contains(QLatin1String("Minimal QWERTY")));
        text->setJson(doc->jsonAt(ptr));
    }

    // Enter adds a comma after a complete member or element that has none, as one undo step; never before a closing
    // bracket, after an opening one, mid-line or inside a string.
    void jsonEnterComma()
    {
        JsonEdit *text = jsonAt(QStringLiteral("/metadata"));
        QVERIFY(text);
        const QString ptr = QStringLiteral("/metadata");
        const int id = lineOf(text, QStringLiteral("\"id\""));
        // Take the comma away, then Enter at the end of the line puts it back before the new line.
        moveTo(text, id);
        QTest::keyClick(text, Qt::Key_Backspace);
        QVERIFY(!text->document()->findBlockByNumber(id).text().endsWith(QLatin1Char(',')));
        QTest::keyClick(text, Qt::Key_Return);
        QVERIFY(text->document()->findBlockByNumber(id).text().endsWith(QLatin1String("\",")));
        QCOMPARE(text->document()->findBlockByNumber(id + 1).text(), QString());
        QCOMPARE(text->textCursor().blockNumber(), id + 1);
        QCOMPARE(text->depth(id + 1), 1);
        text->undo(); // one step: the comma and the new line
        QVERIFY(!text->document()->findBlockByNumber(id).text().endsWith(QLatin1Char(',')));
        QCOMPARE(text->document()->findBlockByNumber(id + 1).text().left(5), QStringLiteral("\"name"));
        // Shift+Enter does the same (no line separator character).
        QTest::keyClick(text, Qt::Key_Return, Qt::ShiftModifier);
        QVERIFY(text->document()->findBlockByNumber(id).text().endsWith(QLatin1String("\",")));
        QVERIFY(!text->toPlainText().contains(QChar(QChar::LineSeparator)));
        text->setJson(doc->jsonAt(ptr));
        // Before the closing bracket, with a comma already, after "{", mid-line: no comma added.
        const QString was = text->toPlainText();
        const int lastLine = lineOf(text, QStringLiteral("]")); // the authors array closes, metadata's } follows
        for (const auto &[line, col] : {std::pair{lastLine, -1}, std::pair{id, -1}, std::pair{0, -1}, std::pair{id, 3}}) {
            text->setJson(doc->jsonAt(ptr));
            moveTo(text, line, col);
            QTest::keyClick(text, Qt::Key_Return);
            QCOMPARE(text->toPlainText().count(QLatin1Char(',')), was.count(QLatin1Char(',')));
        }
        text->setJson(doc->jsonAt(ptr));
        // Enter or a pasted line break mid-line leaves no space at the start of the new line (after ":" or ",").
        text->setJson(doc->jsonAt(ptr));
        moveTo(text, id, 5); // "id":| "en-...
        QTest::keyClick(text, Qt::Key_Return);
        QCOMPARE(text->document()->findBlockByNumber(id + 1).text().left(4), QStringLiteral("\"en-"));
        text->undo();
        QCOMPARE(text->json(), doc->jsonAt(ptr));
        text->setJson(QStringLiteral("[\n1, 2\n]"));
        moveTo(text, 1, 2); // 1,| 2
        QTest::keyClick(text, Qt::Key_Return);
        QCOMPARE(text->toPlainText(), QStringLiteral("[\n1,\n2\n]"));
        text->setJson(doc->jsonAt(ptr));
        moveTo(text, id, 5);
        QApplication::clipboard()->setText(QStringLiteral(" \"x\"\n"));
        text->paste();
        QCOMPARE(text->document()->findBlockByNumber(id).text(), QStringLiteral("\"id\": \"x\""));
        QCOMPARE(text->document()->findBlockByNumber(id + 1).text().left(4), QStringLiteral("\"en-"));
        text->setJson(doc->jsonAt(ptr));
    }

    // Pending changes: marks against the document until Apply or Revert; a document undo refreshes them.
    void jsonPendingChanges()
    {
        JsonEdit *text = jsonAt(QStringLiteral("/metadata"));
        QVERIFY(text);
        // A point size whose line spacing is not a whole number of pixels (as on macOS): a ghost line must be as
        // tall as a text line all the same.
        const QFont oldFont = text->font();
        QFont odd = oldFont;
        odd.setPointSizeF(10.3);
        text->setFont(odd);
        const auto restoreFont = qScopeGuard([&] { text->setFont(oldFont); });
        const QString ptr = QStringLiteral("/metadata");
        auto *p = page<JsonPage>("json");
        using C = jsontext::Changes;
        QVERIFY(text->changes().isEmpty());
        // A changed value: Changed, with the old value.
        const int version = lineOf(text, QStringLiteral("\"version\""));
        moveTo(text, version);
        QTest::keyClick(text, Qt::Key_Left);
        QTest::keyClick(text, Qt::Key_Left);
        QTest::keyClicks(text, QStringLiteral("1"));
        QCOMPARE(text->changes().marks.value(version), C::Changed);
        QCOMPARE(text->changes().was.value(version), QStringLiteral("\"0.1.0\""));
        // An added member: Added; a removed one: ghost lines that push the lines below down.
        const int license = lineOf(text, QStringLiteral("\"license\""));
        moveTo(text, license);
        const int yBefore = text->cursorRect().y();
        QTest::keyClick(text, Qt::Key_Return);
        QTest::keyClicks(text, QStringLiteral("\"homepage\": \"https://example.org\","));
        QCOMPARE(text->changes().marks.value(license + 1), C::Added);
        const int name = lineOf(text, QStringLiteral("\"name\""));
        QTextCursor d(text->document()->findBlockByNumber(name));
        d.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
        d.removeSelectedText();
        QCOMPARE(text->changes().removed.value(name).size(), 1);
        moveTo(text, license - 1);
        QCOMPARE(text->cursorRect().y(), yBefore); // one line removed above, one ghost line drawn instead
        // Revert clears them; Apply too, and a document undo shows them again against the restored value.
        QTest::mouseClick(p->findChild<QPushButton *>(QStringLiteral("jsonRevert")), Qt::LeftButton);
        QVERIFY(text->changes().isEmpty());
        moveTo(text, version);
        QTest::keyClick(text, Qt::Key_Left);
        QTest::keyClick(text, Qt::Key_Left);
        QTest::keyClicks(text, QStringLiteral("1"));
        QVERIFY(!text->changes().isEmpty());
        text->setFocus();
        QTest::mouseClick(p->findChild<QPushButton *>(QStringLiteral("jsonApply")), Qt::LeftButton);
        QVERIFY(text->changes().isEmpty());
        QCOMPARE(doc->valueAt(ptr + QStringLiteral("/version")).toString(), QStringLiteral("0.1.01"));
        text->setFocus();
        moveTo(text, version);
        QTest::keyClicks(text, QStringLiteral(" ")); // the text stays as typed while the editor has the focus
        doc->undo();
        QCOMPARE(text->changes().marks.value(version), C::Changed);
        QCOMPARE(text->changes().was.value(version), QStringLiteral("\"0.1.0\""));
        QTest::mouseClick(p->findChild<QPushButton *>(QStringLiteral("jsonRevert")), Qt::LeftButton);
        QVERIFY(text->changes().isEmpty());
        QVERIFY(!doc->dirty());
    }

    // No visible lag on a whole file: about 2,000 lines, a keystroke that re-indents half of them and repaints.
    void jsonEditorSpeed()
    {
        JsonEdit text;
        QFont f = text.font();
        text.resize(900, 700);
        QString orig = QStringLiteral("{\n  \"m\": [\n");
        for (int i = 0; i < 700; ++i)
            orig += QStringLiteral("    {\n      \"k\": %1\n    },\n").arg(i);
        orig += QStringLiteral("    1\n  ]\n}");
        text.setOriginal(orig);
        QElapsedTimer t;
        t.start();
        text.setJson(orig);
        text.show();
        QVERIFY(QTest::qWaitForWindowExposed(&text));
        const qint64 load = t.elapsed();
        moveTo(&text, 1000, 0);
        t.restart();
        for (int i = 0; i < 10; ++i) {
            QTest::keyClicks(&text, i % 2 ? QStringLiteral("x") : QStringLiteral("["));
            text.viewport()->repaint();
        }
        const qint64 per = t.elapsed() / 10;
        qInfo("load %lld ms, keystroke + repaint %lld ms", load, per);
        QCOMPARE(text.depth(1500), 3 + 5);
        QVERIFY2(per < 40, qPrintable(QString::number(per)));
    }

    // Evidence: the page with pending changes, light and dark (YAKBD_JSON_SHOTS=<folder>; under Xvfb with gtk3 for
    // dark, as screenshots.sh). Without the variable it only checks that the marks are drawn.
    void jsonPendingShots()
    {
        JsonEdit *text = jsonAt(QStringLiteral("/metadata"));
        QVERIFY(text);
        const int version = lineOf(text, QStringLiteral("\"version\""));
        moveTo(text, version);
        QTest::keyClick(text, Qt::Key_Left);
        QTest::keyClick(text, Qt::Key_Left);
        QTest::keyClicks(text, QStringLiteral("1"));
        moveTo(text, lineOf(text, QStringLiteral("\"license\"")));
        QTest::keyClick(text, Qt::Key_Return);
        QTest::keyClicks(text, QStringLiteral("\"homepage\": \"https://example.org\","));
        QTextCursor d(text->document()->findBlockByNumber(lineOf(text, QStringLiteral("\"description\""))));
        d.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
        d.removeSelectedText();
        QVERIFY(text->changes().marks.contains(jsontext::Changes::Added));
        QVERIFY(text->changes().marks.contains(jsontext::Changes::Changed));
        QVERIFY(!text->changes().removed.isEmpty());
        const QString dir = qEnvironmentVariable("YAKBD_JSON_SHOTS");
        if (!dir.isEmpty()) {
            QDir().mkpath(dir);
            win->resize(1100, 640);
            for (auto scheme : {Qt::ColorScheme::Light, Qt::ColorScheme::Dark}) {
                settings->setAppearance(scheme == Qt::ColorScheme::Dark ? QStringLiteral("dark") : QStringLiteral("light"));
                settings->apply();
                QTest::qWait(500);
                win->grab().save(QDir(dir).filePath(scheme == Qt::ColorScheme::Dark ? QStringLiteral("json-pending-dark.png")
                                                                                     : QStringLiteral("json-pending-light.png")));
            }
            settings->setAppearance(QStringLiteral("system"));
            settings->apply();
        }
        text->setJson(doc->jsonAt(QStringLiteral("/metadata")));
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
            QFile k(QStringLiteral(":/yakbd/schema/%1/kbl.known-values.json").arg(schema->version()));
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
        // The new list rebuilt the Windows form: its old rows go once deferred deletes run.
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto *hint = win->findChild<QLabel *>(ptr + QStringLiteral("#knownLabel"));
        QVERIFY(edit && hint);
        QCOMPARE(edit->objectName(), ptr + QStringLiteral("#text"));
        QCOMPARE(combo->count(), 3);
        QCOMPARE(combo->itemText(1), QStringLiteral("0A02")); // what the line edit gets
        QCOMPARE(combo->model()->index(1, 0).data().toString(), QStringLiteral("0A02 — Second test language"));
        QVERIFY(edit->text().isEmpty());
        QVERIFY2(hint->isHidden(), qPrintable(hint->text()));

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
