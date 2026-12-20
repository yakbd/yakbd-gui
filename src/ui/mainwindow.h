// The editor's main window: one QAction per command (menus, buttons and shortcuts use them), the five menus, the
// empty state, the navigation list with its pages (created on first show), the status bar, Preferences and About.
#pragma once

#include "asker.h"

#include <QMainWindow>
#include <QPointer>
#include <functional>
#include <memory>
#include <vector>

class QAction;
class QActionGroup;
class QLabel;
class QListWidget;
class QMenu;
class QMenuBar;
class QProgressBar;
class QSplitter;
class QStackedWidget;
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace kbl {

class AppSettings;
class Cli;
class KblDocument;
class Page;
class ProblemsPanel;
class ReportModel;
class SchemaModel;
class SettingsWindow;
class UpdateBar;
class UpdateCheck;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(KblDocument *doc, ReportModel *report, SchemaModel *schema, Cli *cli, AppSettings *settings,
               QWidget *parent = nullptr);
    ~MainWindow() override;

    // Opens a .kbl.json file of format 0.12 or 0.13; any other file is refused (File › Import reads the other formats, and a
    // file of an earlier format gets yakbd's message). False when it could not (the reason is in the status bar and
    // an error dialog).
    bool openPath(const QString &path);
    // File › Import: a file of another format (Cli::importFormats) becomes an unsaved document with that format's
    // output added (and no other), through yakbd convert. An empty path asks for the file.
    void importFile(const QString &format, const QString &path = {});
    // Adds an output (Layout › Add Build Target…: one undo step) and shows its page; a build target becomes the
    // picked one, so the next check lists what it loses.
    void addTarget(const QString &member);
    // Removes an output after asking (one undo step).
    void removeTarget(const QString &member);
    // Shows a page by its key (keyboard, touch, deadkeys, metadata, settings, hostLayout, an output's member of
    // `targets` (windows, macos, qmk, ...), json); false for an unknown key or a page the file does not show (an
    // output it does not add).
    bool showPage(const QString &key);
    // Shows the part of the document a JSON pointer names, on the page that owns it.
    void navigate(const QString &pointer);
    // The page key that owns a pointer (navigate() shows that page, or the JSON page when the file does not show it).
    static QString pageKeyFor(const QStringList &tokens, bool hasTouch);
    // Build and Build Installer/Archive for the picked target (the dialogs call these; so does --build).
    void buildLayout(const QString &folder);
    void buildArchive(const QString &file);
    void showOpenDialog();
    void showSettings();
    void showAbout();
    void status(const QString &text);

    // Runs action at once, or after the person saved or discarded the unsaved changes; not at all on Cancel.
    void guard(std::function<void()> action);

    // The dialog seam: tests replace it with canned answers.
    Asker &asker() { return *m_asker; }
    void setAsker(std::unique_ptr<Asker> asker) { m_asker = std::move(asker); }

    // The page widget for a key, if it was created (pages are created when first shown).
    Page *pageIfCreated(const QString &key) const;
    QString currentPageKey() const;
    // The menu bar (on Windows it sits in the window's own title bar, so QMainWindow::menuBar() would not find it).
    QMenuBar *menuBar() const { return m_menuBar; }
    // The update check (Help › Check for Updates…, the bar above the content); main.cpp starts the automatic one.
    UpdateCheck *updates() const { return m_updates; }

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    // The field an import without a Windows language points at (noteUnknownLanguage: a note in the Problems panel).
    static constexpr const char *langIdPointer = "/targets/windows/registration/langId";
    void noteUnknownLanguage();
    // Fix on that note when the registry named the DLL under several languages: the DLL is imported again with
    // `-langid auto`, which picks one of them (yakbd-cli docs/dll-import.md).
    bool m_langIdAutoOffered = false;
    void orderTabs();
    struct PageEntry {
        QString key;
        QString title;
        std::function<Page *()> create;
        Page *widget = nullptr;
    };

    void createActions();
    // Shows the rows of the pages the file has: the core's, Host Layout while the file has one or adds an output that
    // reads it, and the added outputs.
    void syncPages();
    bool pageShown(const QString &key) const;
    void showAddTarget();
    void rebuildImportMenu();
    void rebuildExportMenu();
    // The refusal of a file that is not format 0.12 or 0.13 (empty: it is): yakbd's own message when it gives one.
    QString formatRefusal(const QString &path) const;
    void createMenus();
    void createStatusBar();
    QWidget *createEmptyState();
    QWidget *createEditor();
    void registerPages();
    void addPage(const QString &key, const QString &title, std::function<Page *()> create);
    Page *ensurePage(int index);
    void rebuildRecentMenu();
    void rebuildEmptyState();
    void syncDocument();
    void syncUndo();
    void syncCli();
    void saveThen(std::function<void()> action);
    void saveAs(std::function<void()> then);
    void newLayout();
    void closeLayout();
    void openRecent(const QString &path);
    // Layout menu: Target, Validate, Pin, Derive, Build, Build Installer/Archive; Validate soon after a change.
    void createLayoutActions();
    void rebuildTargetMenu();
    void syncLayout();
    void build();
    void buildInstaller();
    // File › Export: the layout in another format (Cli::exportFormats), through a Save dialog.
    void exportAs(const QString &format);
    // A QMK keymap.json needs the board (and the host table) to be read: two Open dialogs, then the import.
    void importKeymap(const QString &path);
    void validateSoon();

    KblDocument *m_doc;
    ReportModel *m_report;
    SchemaModel *m_schema; // the generated forms
    Cli *m_cli;
    AppSettings *m_settings; // recent files, Preferences
    std::unique_ptr<Asker> m_asker;
    QString m_importedFrom;
    bool m_forceClose = false;

    std::vector<PageEntry> m_pages;

    QAction *m_new = nullptr, *m_open = nullptr, *m_save = nullptr, *m_saveAs = nullptr, *m_close = nullptr,
            *m_quit = nullptr, *m_undo = nullptr, *m_redo = nullptr, *m_cut = nullptr, *m_copy = nullptr,
            *m_paste = nullptr, *m_selectAll = nullptr, *m_prefs = nullptr, *m_validate = nullptr,
            *m_problems = nullptr, *m_about = nullptr, *m_spec = nullptr, *m_cliHelp = nullptr,
            *m_clearRecent = nullptr, *m_pin = nullptr, *m_derive = nullptr, *m_compile = nullptr, *m_installer = nullptr,
            *m_checkUpdates = nullptr, *m_langIdAuto = nullptr, *m_addTarget = nullptr, *m_removeTarget = nullptr;
    QActionGroup *m_appearance = nullptr;
    QMenuBar *m_menuBar = nullptr;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_layoutMenu = nullptr;
    QMenu *m_importMenu = nullptr; // its actions: import_<format>
    QMenu *m_exportMenu = nullptr; // its actions: export_<format>, the added formats only
    QMenu *m_targetMenu = nullptr;
    QActionGroup *m_targetGroup = nullptr;
    QTimer *m_validateSoon = nullptr;

    QStackedWidget *m_central = nullptr; // the empty state or the editor
    QWidget *m_empty = nullptr;
    QVBoxLayout *m_recentList = nullptr;
    QLabel *m_recentHeading = nullptr;
    QLabel *m_cliProblem = nullptr;
    QWidget *m_editor = nullptr;
    QLabel *m_layoutName = nullptr;
    QLabel *m_converted = nullptr;
    QListWidget *m_nav = nullptr;
    QToolButton *m_addTargetButton = nullptr; // under the navigation list: Add Build Target…
    QStackedWidget *m_stack = nullptr;
    QSplitter *m_split = nullptr;
    ProblemsPanel *m_problemsPanel = nullptr;

    QLabel *m_statusText = nullptr;
    QProgressBar *m_busy = nullptr;
    QToolButton *m_cliStatus = nullptr;
    QPointer<SettingsWindow> m_settingsWindow;
    UpdateCheck *m_updates = nullptr;
    UpdateBar *m_updateBar = nullptr;
};

} // namespace kbl
