// The Problems panel under the pages: the CLI's report (problems, losses, defaulted choices, all) with counts, the
// target picker and Validate, and the Output of the commands the editor ran. Enter or a double-click on an entry
// that points into the file shows that part of the document; Fix applies the repair the editor knows for the selected
// entry (KblDocument::fixFor: the CLI's repair in the entry's detail, a missing required member, an empty optional
// object) as one undo step. On the editor's own note Fix triggers the note's action (setNoteAction) while it is enabled.
#pragma once

#include <QWidget>

class QAction;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QStackedWidget;
class QTabBar;
class QToolButton;
class QTreeView;

namespace kbl {

class Cli;
class KblDocument;
class ReportModel;

class ProblemsPanel : public QWidget
{
    Q_OBJECT

public:
    // validate: the window's Validate action (the header's button uses it).
    ProblemsPanel(ReportModel *report, Cli *cli, KblDocument *doc, QAction *validate, QWidget *parent = nullptr);

    // The tabs in order: the report's filters, then Output.
    static QStringList filters();
    // About six lines of the report under the header: the height the window gives the panel at first.
    QSize sizeHint() const override;
    // The action Fix offers on the editor's own note (ReportModel::setNote) while the action is enabled; its text
    // follows "Fix: ".
    void setNoteAction(QAction *action);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void syncTabs();
    void syncState();
    void syncTargets();
    void syncEmpty();
    void go(int row);
    void syncFix();
    void fitColumns();

    ReportModel *m_report;
    Cli *m_cli;
    KblDocument *m_doc;
    QTabBar *m_tabs;
    QLabel *m_state;
    QComboBox *m_picker;
    QToolButton *m_validate;
    QToolButton *m_fix; // the selected entry's one-step repair (KblDocument::fixFor), hidden when it has none
    QAction *m_noteAction = nullptr;
    bool m_fixIsNote = false; // Fix shows the note's action
    QStackedWidget *m_pages;
    QStackedWidget *m_listOrEmpty;
    QTreeView *m_list = nullptr;
    QLabel *m_empty;
    QPlainTextEdit *m_output;
};

} // namespace kbl
