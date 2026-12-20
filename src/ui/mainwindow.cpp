#include "mainwindow.h"

#include "appsettings.h"
#include "charpicker.h"
#include "cli.h"
#include "kbldocument.h"
#include "icons.h"
#include "page.h"
#include "pages/deadkeyspage.h"
#include "pages/formpage.h"
#include "pages/boardsection.h"
#include "pages/iconsection.h"
#include "pages/jsonpage.h"
#include "pages/keyboardpage.h"
#include "pages/touchpage.h"
#include "platform.h"
#include "problemspanel.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "settingswindow.h"
#include "ui.h"
#include "updatebar.h"
#include "updatecheck.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QCommandLinkButton>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace kbl {

MainWindow::MainWindow(KblDocument *doc, ReportModel *report, SchemaModel *schema, Cli *cli, AppSettings *settings,
                       QWidget *parent)
    : QMainWindow(parent), m_doc(doc), m_report(report), m_schema(schema), m_cli(cli), m_settings(settings),
      m_asker(std::make_unique<DialogAsker>())
{
    setObjectName(QStringLiteral("mainWindow"));
    doc->setSchema(schema); // edits follow the schema: no partial objects
    // The schema follows the file's format version (before the pages, which refresh on the same signals).
    auto followVersion = [this] { m_schema->setVersion(m_doc->formatVersion()); };
    connect(doc, &KblDocument::changed, this, followVersion);
    connect(doc, &KblDocument::loadedChanged, this, followVersion);
    followVersion();
    // Another version's forms (a fill that raises a file to 0.8) add fields to pages that exist: Tab order again.
    connect(schema, &SchemaModel::versionChanged, this, [this] { QTimer::singleShot(0, this, &MainWindow::orderTabs); });
    setMinimumSize(760, 520); // fits a 1024 x 768 screen with the taskbar, as does the default size below
    const QRect avail = screen() ? screen()->availableGeometry() : QRect();
    resize(avail.width() > 0 ? qMin(1280, avail.width() - 32) : 1280, avail.height() > 0 ? qMin(820, avail.height() - 48) : 820);

    m_updates = new UpdateCheck(cli, settings, this);
    // Install now: unsaved changes first (Cancel keeps the editor open), then the new version starts and this one
    // closes, so that the setup can replace its files without a restart.
    connect(m_updates, &UpdateCheck::installRequested, this, [this] {
        guard([this] {
            if (m_updates->launch()) {
                m_forceClose = true;
                close();
            }
        });
    });
    new CharPicker(settings, this); // hidden until a field's picker button opens it
    registerPages();
    createActions();
    createLayoutActions();
    ui::setActionIcons(this);
    createMenus();
    createStatusBar();
    m_central = new QStackedWidget(this);
    m_central->setObjectName(QStringLiteral("central"));
    m_empty = createEmptyState();
    m_editor = createEditor();
    m_central->addWidget(m_empty);
    m_central->addWidget(m_editor);
    // The update bar (hidden while it has nothing to say) above the empty state or the editor.
    auto *content = new QWidget(this);
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_updateBar = new UpdateBar(m_updates, content);
    column->addWidget(m_updateBar);
    column->addWidget(m_central, 1);
    setCentralWidget(content);
    orderTabs();

    connect(doc, &KblDocument::loadedChanged, this, &MainWindow::syncDocument);
    connect(doc, &KblDocument::filePathChanged, this, &MainWindow::syncDocument);
    connect(doc, &KblDocument::dirtyChanged, this, &MainWindow::syncDocument);
    connect(doc, &KblDocument::changed, this, &MainWindow::syncDocument);
    connect(doc, &KblDocument::undoStateChanged, this, &MainWindow::syncUndo);
    connect(doc, &KblDocument::navigateRequested, this, &MainWindow::navigate);
    connect(cli, &Cli::programChanged, this, &MainWindow::syncCli);
    connect(cli, &Cli::busyChanged, this, &MainWindow::syncCli);
    connect(cli, &Cli::finished, this, [this](const QString &op, bool ok, const QString &message) {
        status(message);
        if (!ok && op != QLatin1String("validate"))
            m_problems->setChecked(true);
        if (!ok && op == QLatin1String("import"))
            m_report->dropImport(false); // the open document is not the converted one: later checks leave it out
        if (ok && op == QLatin1String("import"))
            noteUnknownLanguage();
        if (ok && (op == QLatin1String("import") || op == QLatin1String("pin") || op == QLatin1String("derive")
                   || op == QLatin1String("fill")))
            m_validateSoon->start();
    });
    // The import's note about the Windows language goes once the file has one.
    connect(doc, &KblDocument::changed, this, [this] {
        if (m_report->hasNote() && m_doc->exists(QLatin1String(langIdPointer))) {
            m_report->clearNote();
            syncLayout();
        }
    });
    // An import is a new, unsaved document (Open Recent lists .kbl.json files only).
    connect(cli, &Cli::imported, this, [this](const QString &source) {
        m_importedFrom = source;
        m_settings->setLastFolder(m_settings->folderOf(source));
        syncDocument();
        showPage(QStringLiteral("keyboard"));
    });
    // A .kps or kbdgen bundle of several layouts: the person picks one.
    connect(cli, &Cli::importChoice, this, [this](const QString &source, const QStringList &layouts) {
        QList<Asker::Choice> items;
        for (const QString &l : layouts)
            items << Asker::Choice{l, l, {}};
        m_asker->choose(this, tr("Import from %1").arg(m_settings->fileName(source)),
                        tr("%1 holds several layouts. Pick the one to import.").arg(m_settings->fileName(source)), items,
                        tr("Import"), [this](const QString &layout) {
                            if (!layout.isEmpty())
                                m_cli->takeImported(layout);
                        });
    });
    // The report goes stale with every change to the document or the target; a new check follows shortly.
    connect(doc, &KblDocument::changed, this, [this] {
        if (m_report->total() > 0)
            m_report->setStale(true);
        if (m_doc->loaded())
            m_validateSoon->start();
    });
    connect(cli, &Cli::targetChanged, this, [this] {
        if (m_report->total() > 0)
            m_report->setStale(true);
        if (m_doc->loaded()) // closing the file changes the target too: nothing to check then
            m_validateSoon->start();
        syncLayout();
    });
    connect(cli, &Cli::programChanged, this, &MainWindow::rebuildTargetMenu);
    connect(cli, &Cli::programChanged, this, &MainWindow::rebuildImportMenu);
    connect(cli, &Cli::programChanged, this, &MainWindow::rebuildExportMenu);
    // Adding or removing an output (also by Undo, the JSON page or another file) changes what the menus offer.
    connect(cli, &Cli::addedTargetsChanged, this, &MainWindow::rebuildTargetMenu);
    connect(cli, &Cli::addedTargetsChanged, this, &MainWindow::rebuildExportMenu);
    // A check that starts makes a pending one unnecessary.
    connect(cli, &Cli::busyChanged, this, [this] {
        if (m_cli->busy() && m_cli->operation() == QLatin1String("validate"))
            m_validateSoon->stop();
    });
    connect(settings, &AppSettings::recentFilesChanged, this, &MainWindow::rebuildRecentMenu);
    connect(settings, &AppSettings::recentFilesChanged, this, &MainWindow::rebuildEmptyState);
    connect(settings, &AppSettings::appearanceChanged, this, [this] {
        for (QAction *a : m_appearance->actions())
            a->setChecked(a->data().toString() == m_settings->appearance());
    });
    rebuildRecentMenu();
    rebuildEmptyState();
    syncDocument();
    syncUndo();
    syncCli();
}

MainWindow::~MainWindow() = default;

// ---------------------------------------------------------------------------------------------------------------
// Pages: one line each, in navigation order. A page without a factory shows a placeholder until its widgets exist.

void MainWindow::registerPages()
{
    addPage(QStringLiteral("keyboard"), tr("Keyboard"), [this] { return new KeyboardPage(m_doc, m_settings); });
    addPage(QStringLiteral("touch"), tr("Touch Layout"), [this] { return new TouchPage(m_doc, m_cli); });
    addPage(QStringLiteral("deadkeys"), tr("Dead Keys"), [this] { return new DeadKeysPage(m_doc); });
    addPage(QStringLiteral("metadata"), tr("Metadata"), [this] { return FormPage::create(QStringLiteral("metadata"), m_doc, m_schema); });
    addPage(QStringLiteral("settings"), tr("Behaviour"), [this] { return FormPage::create(QStringLiteral("settings"), m_doc, m_schema); });
    addPage(QStringLiteral("hostLayout"), tr("Host Layout"), [this] {
        FormPage *p = FormPage::create(QStringLiteral("hostLayout"), m_doc, m_schema);
        p->addSection(new BoardSection(QStringLiteral("host"), m_doc, m_cli, m_settings, [this]() -> Asker & { return *m_asker; }),
                      QLatin1String(BoardSection::hostPointer), true);
        return p;
    });
    // One page per output (SPEC §16), shown while the file adds it; each ends with its Remove button.
    for (const QVariant &v : Cli::outputs()) {
        const QString member = v.toMap().value(QStringLiteral("member")).toString();
        addPage(member, v.toMap().value(QStringLiteral("label")).toString(), [this, member] {
            FormPage *p = FormPage::create(member, m_doc, m_schema);
            if (member == QLatin1String("windows"))
                p->addSection(new IndicatorIconSection(m_doc, m_cli, m_report, m_settings, [this]() -> Asker & { return *m_asker; }),
                              QLatin1String(IndicatorIconSection::pointer));
            if (member == QLatin1String("qmk"))
                p->addSection(new BoardSection(QStringLiteral("board"), m_doc, m_cli, m_settings, [this]() -> Asker & { return *m_asker; }),
                              QLatin1String(BoardSection::pointer), true);
            auto *remove = new QPushButton(tr("Remove Target…"));
            remove->setAccessibleName(tr("Remove %1").arg(m_cli->targetLabel(member)));
            remove->setObjectName(QStringLiteral("removeTarget"));
            connect(remove, &QPushButton::clicked, this, [this, member] { removeTarget(member); });
            auto *row = new QWidget;
            auto *h = new QHBoxLayout(row);
            h->setContentsMargins(0, 12, 0, 0);
            h->addWidget(remove);
            h->addStretch(1);
            p->addFooter(row);
            return p;
        });
    }
    addPage(QStringLiteral("json"), tr("JSON"), [this] { return new JsonPage(m_doc, m_schema); });
}

void MainWindow::addPage(const QString &key, const QString &title, std::function<Page *()> create)
{
    if (!create)
        create = [title] { return new PlaceholderPage(title); };
    m_pages.push_back({key, title, std::move(create)});
}

Page *MainWindow::ensurePage(int index)
{
    if (index < 0 || index >= int(m_pages.size()))
        return nullptr;
    PageEntry &e = m_pages[size_t(index)];
    if (!e.widget) {
        e.widget = e.create();
        e.widget->setObjectName(e.key + QStringLiteral("Page"));
        m_stack->addWidget(e.widget);
    }
    return e.widget;
}

// Tab goes in reading order: the update bar above the content, then the empty state's buttons or the navigation,
// the page and the Problems panel (hidden ones are skipped). A page made later, the editor moved into the window,
// recent files listed again or the bar made after the editor would otherwise come after what they precede.
void MainWindow::orderTabs()
{
    QList<QWidget *> order;
    for (QWidget *root : {static_cast<QWidget *>(m_updateBar), m_empty, static_cast<QWidget *>(m_nav),
                          static_cast<QWidget *>(m_addTargetButton), static_cast<QWidget *>(m_stack),
                          static_cast<QWidget *>(m_problemsPanel)}) {
        if (!root)
            continue;
        if ((root->focusPolicy() & Qt::TabFocus) && !order.contains(root))
            order << root;
        for (QWidget *w = root->nextInFocusChain(); w != root; w = w->nextInFocusChain())
            if (root->isAncestorOf(w) && (w->focusPolicy() & Qt::TabFocus) && !order.contains(w)
                && !(w->parentWidget() && (w->parentWidget()->focusPolicy() & Qt::TabFocus)))
                order << w; // a compound widget (a tab bar and its scroll buttons) moves as one
    }
    for (qsizetype i = 1; i < order.size(); ++i)
        QWidget::setTabOrder(order[i - 1], order[i]);
}

Page *MainWindow::pageIfCreated(const QString &key) const
{
    for (const PageEntry &e : m_pages)
        if (e.key == key)
            return e.widget;
    return nullptr;
}

QString MainWindow::currentPageKey() const
{
    const int row = m_nav ? m_nav->currentRow() : -1; // no list yet while the menus are made
    return row >= 0 && row < int(m_pages.size()) ? m_pages[size_t(row)].key : QString();
}

bool MainWindow::showPage(const QString &key)
{
    for (int i = 0; i < int(m_pages.size()); ++i)
        if (m_pages[size_t(i)].key == key) {
            if (m_nav->isRowHidden(i))
                return false;
            m_nav->setCurrentRow(i);
            return true;
        }
    return false;
}

QString MainWindow::pageKeyFor(const QStringList &t, bool hasTouch)
{
    const QString first = t.value(0), second = t.value(1);
    if (first == QLatin1String("touch") || first == QLatin1String("flicks") || (first == QLatin1String("keys") && hasTouch))
        return QStringLiteral("touch");
    if (first == QLatin1String("hardware") || first == QLatin1String("positions"))
        return QStringLiteral("keyboard");
    if (first == QLatin1String("deadKeys"))
        return QStringLiteral("deadkeys");
    if (first == QLatin1String("metadata") || first == QLatin1String("settings"))
        return first;
    if (first == QLatin1String("hostLayout"))
        return first;
    if (first == QLatin1String("targets"))
        for (const QVariant &v : Cli::outputs())
            if (v.toMap().value(QStringLiteral("member")).toString() == second)
                return second;
    return QStringLiteral("json");
}

void MainWindow::navigate(const QString &pointer)
{
    const QStringList tokens = m_doc->splitPointer(pointer);
    if (tokens.isEmpty())
        return;
    QString key = pageKeyFor(tokens, m_doc->exists(QStringLiteral("/touch")));
    if (!pageShown(key))
        key = QStringLiteral("json"); // an output the file does not add: the JSON page shows what is there
    showPage(key);
    if (Page *p = pageIfCreated(key))
        p->select(pointer);
}

// ---------------------------------------------------------------------------------------------------------------
// Actions and menus

void MainWindow::createActions()
{
    const bool mac = m_settings->platform() == QLatin1String("macos");
    const bool windows = m_settings->platform() == QLatin1String("windows");
    auto make = [this](const QString &text, const QString &name, auto slot) {
        auto *a = new QAction(text, this);
        a->setObjectName(name);
        connect(a, &QAction::triggered, this, slot);
        addAction(a); // shortcuts work while the menu bar is hidden or native
        return a;
    };
    m_new = make(tr("&New"), QStringLiteral("newAction"), [this] { guard([this] { newLayout(); }); });
    m_new->setShortcut(QKeySequence::New);
    m_open = make(tr("&Open…"), QStringLiteral("openAction"), [this] { guard([this] { showOpenDialog(); }); });
    m_open->setShortcut(QKeySequence::Open);
    m_save = make(tr("&Save"), QStringLiteral("saveAction"), [this] { saveThen(nullptr); });
    m_save->setShortcut(QKeySequence::Save);
    m_saveAs = make(tr("Save &As…"), QStringLiteral("saveAsAction"), [this] { saveAs(nullptr); });
    m_saveAs->setShortcut(QKeySequence::SaveAs);
    m_close = make(tr("&Close"), QStringLiteral("closeAction"), [this] { guard([this] { closeLayout(); }); });
    m_close->setShortcut(QKeySequence::Close);
    m_quit = make(windows ? tr("E&xit") : tr("&Quit"), QStringLiteral("quitAction"), [this] { close(); });
    m_quit->setShortcut(QKeySequence::Quit);
    m_quit->setMenuRole(QAction::QuitRole);
    m_clearRecent = new QAction(tr("&Clear Menu"), this);
    connect(m_clearRecent, &QAction::triggered, m_settings, &AppSettings::clearRecent);

    m_undo = make(tr("&Undo"), QStringLiteral("undoAction"), [this] { m_doc->undo(); });
    m_undo->setShortcut(QKeySequence::Undo);
    m_redo = make(tr("&Redo"), QStringLiteral("redoAction"), [this] { m_doc->redo(); });
    m_redo->setShortcut(QKeySequence::Redo);
    // Cut, Copy, Paste and Select All act on the focused text field (a focused field takes the keys itself).
    auto forward = [](const char *method) {
        return [method] {
            QWidget *w = QApplication::focusWidget();
            if (w && w->metaObject()->indexOfMethod(QByteArray(method) + "()") >= 0)
                QMetaObject::invokeMethod(w, method);
        };
    };
    m_cut = make(tr("Cu&t"), QStringLiteral("cutAction"), forward("cut"));
    m_cut->setShortcut(QKeySequence::Cut);
    m_copy = make(tr("&Copy"), QStringLiteral("copyAction"), forward("copy"));
    m_copy->setShortcut(QKeySequence::Copy);
    m_paste = make(tr("&Paste"), QStringLiteral("pasteAction"), forward("paste"));
    m_paste->setShortcut(QKeySequence::Paste);
    m_selectAll = make(tr("Select &All"), QStringLiteral("selectAllAction"), forward("selectAll"));
    m_selectAll->setShortcut(QKeySequence::SelectAll);
    m_prefs = make(mac ? tr("Settings…") : tr("&Preferences…"), QStringLiteral("preferencesAction"), [this] { showSettings(); });
    // ⌘, on macOS even when the platform theme gives no key bindings (offscreen runs); elsewhere the platform's
    // standard key, which Windows and most Linux desktops do not have.
    m_prefs->setShortcut(mac ? QKeySequence(Qt::CTRL | Qt::Key_Comma) : QKeySequence(QKeySequence::Preferences));
    m_prefs->setMenuRole(QAction::PreferencesRole);

    m_problems = make(tr("&Problems Panel"), QStringLiteral("problemsAction"), [] {});
    m_problems->setCheckable(true);
    m_problems->setChecked(true);
    m_problems->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+M")));
    m_appearance = new QActionGroup(this);
    const std::pair<QString, QString> modes[] = {{QStringLiteral("system"), tr("Follow &System")},
                                                 {QStringLiteral("light"), tr("&Light")},
                                                 {QStringLiteral("dark"), tr("&Dark")}};
    for (const auto &[mode, text] : modes) {
        auto *a = new QAction(text, m_appearance);
        a->setObjectName(QStringLiteral("appearance_") + mode);
        a->setData(mode);
        a->setCheckable(true);
        a->setChecked(m_settings->appearance() == mode);
        connect(a, &QAction::triggered, this, [this, mode] { m_settings->setAppearance(mode); });
    }

    m_validate = make(tr("&Validate"), QStringLiteral("validateAction"), [this] {
        m_problems->setChecked(true);
        m_cli->validate();
    });
    m_validate->setShortcut(QKeySequence(Qt::Key_F7));
    m_addTarget = make(tr("&Add Build Target…"), QStringLiteral("addTargetAction"), [this] { showAddTarget(); });
    m_removeTarget = make(tr("&Remove Target…"), QStringLiteral("removeTargetAction"), [this] {
        const QString key = currentPageKey();
        if (m_doc->hasTarget(key))
            removeTarget(key);
    });

    m_spec = make(tr("Format &Specification"), QStringLiteral("specAction"), [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/yakbd/kbl-spec/blob/main/SPEC.md")));
    });
    m_cliHelp = make(tr("Command-Line &Tool"), QStringLiteral("cliHelpAction"), [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/yakbd/yakbd-cli#readme")));
    });
    m_checkUpdates = make(tr("Check for &Updates…"), QStringLiteral("checkUpdatesAction"), [this] { m_updates->checkNow(); });
    m_checkUpdates->setMenuRole(QAction::NoRole); // stays in Help on macOS too (the documentation names it there)
    m_about = make(tr("&About YAKBD Editor"), QStringLiteral("aboutAction"), [this] { showAbout(); });
    m_about->setMenuRole(QAction::AboutRole);
}

void MainWindow::createMenus()
{
    m_menuBar = new QMenuBar(this);
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->setObjectName(QStringLiteral("fileMenu"));
    file->addAction(m_new);
    file->addAction(m_open);
    m_recentMenu = file->addMenu(tr("Open &Recent"));
    m_recentMenu->setObjectName(QStringLiteral("recentMenu"));
    file->addSeparator();
    file->addAction(m_save);
    file->addAction(m_saveAs);
    m_importMenu = file->addMenu(tr("&Import"));
    m_importMenu->setObjectName(QStringLiteral("importMenu"));
    m_exportMenu = file->addMenu(tr("&Export"));
    m_exportMenu->setObjectName(QStringLiteral("exportMenu"));
    rebuildImportMenu();
    rebuildExportMenu();
    file->addSeparator();
    file->addAction(m_close);
    file->addSeparator();
    file->addAction(m_quit);

    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    edit->setObjectName(QStringLiteral("editMenu"));
    edit->addAction(m_undo);
    edit->addAction(m_redo);
    edit->addSeparator();
    edit->addAction(m_cut);
    edit->addAction(m_copy);
    edit->addAction(m_paste);
    edit->addAction(m_selectAll);
    edit->addSeparator();
    edit->addAction(m_prefs);

    QMenu *view = menuBar()->addMenu(tr("&View"));
    view->setObjectName(QStringLiteral("viewMenu"));
    view->addAction(m_problems);
    view->addSeparator();
    QMenu *appearance = view->addMenu(tr("&Appearance"));
    appearance->setObjectName(QStringLiteral("appearanceMenu"));
    appearance->addActions(m_appearance->actions());

    m_layoutMenu = menuBar()->addMenu(tr("&Layout"));
    m_layoutMenu->setObjectName(QStringLiteral("layoutMenu"));
    m_targetMenu = m_layoutMenu->addMenu(tr("&Target"));
    m_targetMenu->setObjectName(QStringLiteral("targetMenu"));
    m_layoutMenu->addAction(m_addTarget);
    m_layoutMenu->addAction(m_removeTarget);
    m_layoutMenu->addSeparator();
    m_layoutMenu->addAction(m_validate);
    m_layoutMenu->addAction(m_pin);
    m_layoutMenu->addAction(m_derive);
    m_layoutMenu->addSeparator();
    m_layoutMenu->addAction(m_compile);
    m_layoutMenu->addAction(m_installer);
    rebuildTargetMenu();

    QMenu *help = menuBar()->addMenu(tr("&Help"));
    help->setObjectName(QStringLiteral("helpMenu"));
    help->addAction(m_spec);
    help->addAction(m_cliHelp);
    help->addSeparator();
    help->addAction(m_checkUpdates);
    help->addAction(m_about);
    if (!ui::installWindowChrome(this, m_menuBar))
        setMenuBar(m_menuBar);
}

void MainWindow::rebuildImportMenu()
{
    // The formats this yakbd reads, each through its own dialog (a kbdgen bundle is a folder, an XKB symbols file has
    // no suffix).
    m_importMenu->clear();
    for (const QVariant &v : m_cli->importFormats()) {
        const QVariantMap f = v.toMap();
        const QString format = f.value(QStringLiteral("format")).toString();
        const QString suffix = f.value(QStringLiteral("suffix")).toString();
        const QString label = f.value(QStringLiteral("label")).toString();
        auto *a = m_importMenu->addAction(format == QLatin1String("qmk") || suffix.isEmpty() ? tr("%1…").arg(label)
                                                                                                 : tr("%1 (%2)…").arg(label, suffix));
        a->setObjectName(QStringLiteral("import_") + format);
        connect(a, &QAction::triggered, this, [this, format] { guard([this, format] { importFile(format); }); });
    }
    m_importMenu->setEnabled(!m_importMenu->isEmpty());
}

void MainWindow::rebuildExportMenu()
{
    // The formats the file adds (Layout › Add Build Target…), that this yakbd writes.
    m_exportMenu->clear();
    for (const QVariant &v : m_cli->exportFormats()) {
        const QVariantMap e = v.toMap();
        if (!e.value(QStringLiteral("added")).toBool())
            continue;
        const QString format = e.value(QStringLiteral("format")).toString();
        const QString suffix = e.value(QStringLiteral("suffix")).toString();
        auto *a = m_exportMenu->addAction(e.value(QStringLiteral("folder")).toBool() || suffix.isEmpty()
                                              ? tr("%1…").arg(e.value(QStringLiteral("label")).toString())
                                              : tr("%1 (%2)…").arg(e.value(QStringLiteral("label")).toString(), suffix));
        a->setObjectName(QStringLiteral("export_") + format);
        connect(a, &QAction::triggered, this, [this, format] { exportAs(format); });
    }
    syncLayout();
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    const QStringList recent = m_settings->recentFiles();
    for (int i = 0; i < recent.size(); ++i) {
        const QString path = recent[i];
        QAction *a = m_recentMenu->addAction((i < 9 ? QStringLiteral("&%1  ").arg(i + 1) : QString()) + m_settings->fileName(path));
        a->setToolTip(m_settings->nativePath(path));
        connect(a, &QAction::triggered, this, [this, path] { openRecent(path); });
    }
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(m_clearRecent);
    m_recentMenu->setEnabled(!recent.isEmpty());
}

void MainWindow::createStatusBar()
{
    setStatusBar(new ui::PlainStatusBar(this));
    m_statusText = new ui::ElidedLabel(this);
    m_statusText->setObjectName(QStringLiteral("statusText"));
    m_statusText->setMinimumWidth(1); // long messages elide instead of widening the window
    statusBar()->addWidget(m_statusText, 1);
    m_busy = new QProgressBar(this);
    m_busy->setRange(0, 0);
    m_busy->setMaximumWidth(80);
    m_busy->setMaximumHeight(14);
    m_busy->setTextVisible(false);
    m_busy->setAccessibleName(tr("Working"));
    statusBar()->addPermanentWidget(m_busy);
    m_cliStatus = new QToolButton(this);
    m_cliStatus->setObjectName(QStringLiteral("cliStatus"));
    m_cliStatus->setAutoRaise(true);
    connect(m_cliStatus, &QToolButton::clicked, this, &MainWindow::showSettings);
    statusBar()->addPermanentWidget(m_cliStatus);
}

// ---------------------------------------------------------------------------------------------------------------
// Window content

QWidget *MainWindow::createEmptyState()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("emptyState"));
    auto *outer = new QHBoxLayout(page);
    auto *column = new QWidget(page);
    column->setMaximumWidth(460);
    outer->addStretch(1);
    outer->addWidget(column, 3);
    outer->addStretch(1);
    auto *v = new QVBoxLayout(column);
    v->addStretch(1);
    auto *title = new QLabel(tr("No layout open"), column);
    title->setFont(ui::font(ui::Title));
    v->addWidget(title);
    auto *text = new QLabel(tr("Open a .kbl.json layout, or start a new one from a small QWERTY template. File › Import "
                               "converts a layout of another format. A layout holds the keys, layers and behaviour; "
                               "the targets it builds for are added to it one by one (Layout › Add Build Target…)."),
                            column);
    text->setWordWrap(true);
    v->addWidget(text);
    auto *buttons = new QHBoxLayout;
    auto *open = new QPushButton(m_open->text().remove(QLatin1Char('&')), column);
    open->setObjectName(QStringLiteral("emptyOpen"));
    open->setDefault(true);
    connect(open, &QPushButton::clicked, m_open, &QAction::trigger);
    auto *create = new QPushButton(m_new->text().remove(QLatin1Char('&')), column);
    create->setObjectName(QStringLiteral("emptyNew"));
    connect(create, &QPushButton::clicked, m_new, &QAction::trigger);
    buttons->addWidget(open);
    buttons->addWidget(create);
    buttons->addStretch(1);
    v->addLayout(buttons);
    m_recentHeading = new QLabel(tr("Recent"), column);
    m_recentHeading->setFont(ui::font(ui::Subtitle));
    v->addSpacing(8);
    v->addWidget(m_recentHeading);
    m_recentList = new QVBoxLayout;
    m_recentList->setSpacing(0);
    v->addLayout(m_recentList);
    m_cliProblem = new QLabel(column);
    m_cliProblem->setObjectName(QStringLiteral("cliProblem"));
    m_cliProblem->setWordWrap(true);
    v->addWidget(m_cliProblem);
    v->addStretch(2);
    page->setFocusProxy(open);
    return page;
}

void MainWindow::rebuildEmptyState()
{
    while (QLayoutItem *item = m_recentList->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const QStringList recent = m_settings->recentFiles().mid(0, 5);
    for (const QString &path : recent) {
        auto *b = new QCommandLinkButton(m_settings->fileName(path), m_settings->nativePath(path), m_empty);
        connect(b, &QCommandLinkButton::clicked, this, [this, path] { openRecent(path); });
        m_recentList->addWidget(b);
    }
    m_recentHeading->setVisible(!recent.isEmpty());
    orderTabs(); // the new buttons were added at the end of the focus chain
}

QWidget *MainWindow::createEditor()
{
    auto *editor = new QSplitter(Qt::Horizontal, this);
    editor->setObjectName(QStringLiteral("editor"));
    editor->setChildrenCollapsible(false);

    auto *side = new QWidget(editor);
    side->setObjectName(QStringLiteral("navigationPane"));
    auto *sv = new QVBoxLayout(side);
    sv->setContentsMargins(0, 0, 0, 0);
    m_layoutName = new ui::ElidedLabel(side);
    m_layoutName->setObjectName(QStringLiteral("layoutName"));
    m_layoutName->setFont(ui::font(ui::Subtitle));
    m_layoutName->setContentsMargins(8, 8, 8, 0);
    m_layoutName->setMinimumWidth(1);
    sv->addWidget(m_layoutName);
    m_converted = new QLabel(side);
    m_converted->setObjectName(QStringLiteral("convertedNote"));
    m_converted->setFont(ui::font(ui::Caption));
    m_converted->setWordWrap(true);
    m_converted->setContentsMargins(8, 0, 8, 0);
    sv->addWidget(m_converted);
    m_nav = new QListWidget(side);
    m_nav->setObjectName(QStringLiteral("sidebar"));
    m_nav->setAccessibleName(tr("Sections"));
    m_nav->setProperty("winuiNavigationView", true);
    m_nav->setFrameShape(QFrame::NoFrame);
    m_nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_nav->setTextElideMode(Qt::ElideRight);
    // The pane stands on the window's surface (Mica on Windows) as WinUI's NavigationView does: no fill of its own.
    m_nav->viewport()->setAutoFillBackground(false);
    // WinUI3Style refreshes a navigation view's palette only when the style owns the window's backdrop (here
    // QWindowKit does): the list kept the palette it started with, and after a light/dark switch drew its old text
    // colour (white on the light window) on its old fill. After each change of the application palette (watched on
    // the application object, which gets the event once) it takes that palette, queued so that the style's refresh
    // is done, with every role set (QWidget::setPalette ignores roles that are not set).
    struct FollowPalette : QObject
    {
        QWidget *view;
        explicit FollowPalette(QWidget *v) : QObject(v), view(v) {}
        bool eventFilter(QObject *watched, QEvent *e) override
        {
            if (watched == qApp && e->type() == QEvent::ApplicationPaletteChange)
                QMetaObject::invokeMethod(
                    this,
                    [this] {
                        QPalette p = QGuiApplication::palette();
                        p.setResolveMask(~QPalette::ResolveMask(0));
                        view->setPalette(p);
                    },
                    Qt::QueuedConnection);
            return false;
        }
    };
    qApp->installEventFilter(new FollowPalette(m_nav));
    for (const PageEntry &e : m_pages)
        m_nav->addItem(new QListWidgetItem(ui::icon(ui::pageIconName(e.key)), e.title));
    sv->addWidget(m_nav, 1);
    // Below the pages: the way to add an output, always in view.
    m_addTargetButton = new QToolButton(side);
    m_addTargetButton->setObjectName(QStringLiteral("addTargetButton"));
    m_addTargetButton->setDefaultAction(m_addTarget);
    m_addTargetButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_addTargetButton->setAutoRaise(true);
    m_addTargetButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_addTargetButton->setFocusPolicy(Qt::StrongFocus);
    sv->addWidget(m_addTargetButton);
    side->setMinimumWidth(156);
    side->setMaximumWidth(260);

    m_split = new QSplitter(Qt::Vertical, editor);
    m_split->setChildrenCollapsible(false);
    m_stack = new QStackedWidget(m_split);
    m_stack->setObjectName(QStringLiteral("pages"));
    m_split->addWidget(m_stack);
    m_problemsPanel = new ProblemsPanel(m_report, m_cli, m_doc, m_validate, m_split);
    m_problemsPanel->setNoteAction(m_langIdAuto);
    m_split->addWidget(m_problemsPanel);
    m_split->setStretchFactor(0, 1);
    m_split->setStretchFactor(1, 0);
    // The panel's height once the splitter has its real size (setSizes before that only sets proportions): the one the
    // person dragged it to last (kept in the settings), else its preferred height up to two fifths of the space; later
    // drags and window resizes keep what the person chose.
    struct FirstSize : QObject {
        QSplitter *split;
        QWidget *panel;
        int remembered;
        FirstSize(QSplitter *s, QWidget *p, int r) : QObject(s), split(s), panel(p), remembered(r) {}
        bool eventFilter(QObject *, QEvent *e) override
        {
            if (e->type() == QEvent::Resize && split->height() > 0) {
                const int h = split->height() - split->handleWidth();
                const int min = panel->minimumSizeHint().height();
                const int want = remembered > 0 ? qBound(min, remembered, qMax(min, h * 2 / 3))
                                                : qMax(min, qMin(panel->sizeHint().height(), h * 2 / 5));
                split->setSizes({h - want, want});
                split->removeEventFilter(this);
                deleteLater();
            }
            return false;
        }
    };
    m_split->installEventFilter(new FirstSize(m_split, m_problemsPanel, m_settings ? m_settings->problemsHeight() : 0));
    connect(m_split, &QSplitter::splitterMoved, this, [this] {
        if (m_settings && m_problemsPanel->isVisible())
            m_settings->setProblemsHeight(m_problemsPanel->height());
    });
    connect(m_problems, &QAction::toggled, m_problemsPanel, &QWidget::setVisible);

    editor->addWidget(side);
    editor->addWidget(m_split);
    editor->setStretchFactor(1, 1);
    editor->setSizes({width() < 1100 ? 156 : 190, width()});

    connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
        if (Page *p = ensurePage(row)) {
            m_stack->setCurrentWidget(p);
            orderTabs();
        }
        syncLayout(); // Remove Target follows the page shown
    });
    m_nav->setCurrentRow(0);
    return editor;
}

// ---------------------------------------------------------------------------------------------------------------
// State

void MainWindow::syncDocument()
{
    const bool loaded = m_doc->loaded();
    if (loaded) {
        setWindowTitle(m_doc->displayName() + QStringLiteral("[*] – ") + QGuiApplication::applicationDisplayName());
        setWindowModified(m_doc->dirty());
        const QString name = m_doc->valueAt(QStringLiteral("/metadata/name")).toString();
        m_layoutName->setText(name.isEmpty() ? m_doc->displayName() : name);
        m_layoutName->setToolTip(m_layoutName->text());
        m_converted->setText(tr("Converted from %1, not saved yet").arg(m_settings->fileName(m_importedFrom)));
        m_converted->setVisible(!m_importedFrom.isEmpty());
    } else {
        setWindowTitle(QGuiApplication::applicationDisplayName());
        setWindowModified(false);
    }
    QWidget *want = loaded ? m_editor : m_empty;
    if (m_central->currentWidget() != want) {
        m_central->setCurrentWidget(want);
        if (isVisible())
            (loaded ? static_cast<QWidget *>(m_nav) : m_empty)->setFocus();
    }
    for (QAction *a : {m_save, m_saveAs, m_close})
        a->setEnabled(loaded);
    syncPages();
    syncLayout();
}

bool MainWindow::pageShown(const QString &key) const
{
    if (key == QLatin1String("hostLayout")) {
        if (m_doc->exists(QStringLiteral("/hostLayout")))
            return true;
        for (const char *m : {"qmk", "via", "vial", "kanata"})
            if (m_doc->hasTarget(QLatin1String(m)))
                return true;
        return false;
    }
    for (const QVariant &v : Cli::outputs())
        if (v.toMap().value(QStringLiteral("member")).toString() == key)
            return m_doc->hasTarget(key);
    return true; // a page of the core
}

void MainWindow::syncPages()
{
    if (!m_nav)
        return;
    bool changed = false;
    for (int i = 0; i < int(m_pages.size()); ++i) {
        const bool hide = !pageShown(m_pages[size_t(i)].key);
        if (m_nav->isRowHidden(i) != hide) {
            m_nav->setRowHidden(i, hide);
            changed = true;
        }
    }
    // The page shown went (its output removed, another file): the nearest shown page above it.
    int row = m_nav->currentRow();
    if (row >= 0 && m_nav->isRowHidden(row)) {
        while (row > 0 && m_nav->isRowHidden(row))
            --row;
        m_nav->setCurrentRow(row);
    }
    if (changed)
        orderTabs();
}

void MainWindow::syncUndo()
{
    m_undo->setText(m_doc->undoText().isEmpty() ? tr("&Undo") : tr("&Undo %1").arg(m_doc->undoText()));
    m_redo->setText(m_doc->redoText().isEmpty() ? tr("&Redo") : tr("&Redo %1").arg(m_doc->redoText()));
    m_undo->setEnabled(m_doc->canUndo());
    m_redo->setEnabled(m_doc->canRedo());
}

void MainWindow::syncCli()
{
    const bool ok = m_cli->available();
    m_cliStatus->setText(ok ? tr("yakbd %1").arg(m_cli->version()) : tr("yakbd not found"));
    m_cliStatus->setToolTip(ok ? m_settings->nativePath(m_cli->program()) : m_cli->problem());
    m_cliStatus->setAccessibleName(m_cliStatus->text());
    m_busy->setVisible(m_cli->busy());
    m_cliProblem->setText(m_cli->problem() + QLatin1Char(' ')
                          + tr("Editing works without it; checking, converting and building need it."));
    m_cliProblem->setVisible(!ok);
    syncLayout();
}

void MainWindow::status(const QString &text)
{
    m_statusText->setText(text);
    m_statusText->setToolTip(text);
}

// ---------------------------------------------------------------------------------------------------------------
// Commands

void MainWindow::noteUnknownLanguage()
{
    // The CLI says what a DLL lacked (dll.registrationMissing, with the registry's candidates when it looked); the
    // editor asks nothing and only points at the field, which stays optional. When the registry named the DLL under
    // several languages (candidates, nothing taken), Fix on the note imports it again with `-langid auto`.
    m_langIdAutoOffered = false;
    const ReportEntry *missing = nullptr;
    for (const ReportEntry &e : m_report->entries())
        if (e.kind == QLatin1String("dll.registrationMissing"))
            missing = &e;
    if (!missing || m_doc->exists(QLatin1String(langIdPointer)))
        return;
    QStringList candidates;
    const QJsonObject registry =
        QJsonDocument::fromJson(missing->detail.toUtf8()).object().value(QStringLiteral("registry")).toObject();
    for (const QJsonValue &c : registry.value(QStringLiteral("candidates")).toArray()) {
        if (c.isString()) {
            candidates << c.toString();
            continue;
        }
        const QJsonObject o = c.toObject();
        const QString lang = o.value(QStringLiteral("langId")).toString(), klid = o.value(QStringLiteral("klid")).toString();
        candidates << (lang.isEmpty() ? klid : klid.isEmpty() ? lang : tr("%1 (KLID %2)").arg(lang, klid));
    }
    ReportEntry note;
    note.entryClass = QStringLiteral("diagnostic");
    note.severity = QStringLiteral("info");
    note.pointer = QLatin1String(langIdPointer);
    note.missing = true;
    // Without the registry's candidates it says no more than the CLI's warning at the same field (yakbd 0.6).
    note.yields = candidates.isEmpty();
    note.message = tr("Windows language not known. Pick one (optional: without it the installer uses the user's "
                      "keyboard language)");
    if (!candidates.isEmpty())
        note.message += tr(". This computer names the file under: %1").arg(candidates.join(QStringLiteral(", ")));
    m_report->setNote(note);
    m_langIdAutoOffered = !candidates.isEmpty() && !m_cli->importedWithLangIdAuto();
    m_langIdAuto->setToolTip(tr("Import %1 again with yakbd convert -langid auto: yakbd picks one of the languages "
                                "this computer lists it under")
                                 .arg(m_settings->fileName(m_importedFrom)));
    syncLayout();
}

bool MainWindow::openPath(const QString &path)
{
    const QString name = m_settings->fileName(path);
    QString why;
    if (!Cli::isKblFile(path))
        why = tr("%1 is not a .kbl.json file. Open reads .kbl.json files; File › Import converts a layout of another "
                 "format.").arg(name);
    else if (QFileInfo(path).isFile())
        why = formatRefusal(path);
    if (!why.isEmpty()) {
        status(why);
        m_asker->error(this, why);
        return false;
    }
    if (!m_doc->open(path)) {
        status(m_doc->lastError());
        m_asker->error(this, m_doc->lastError());
        return false;
    }
    m_settings->addRecent(path);
    m_settings->setLastFolder(m_settings->folderOf(path));
    m_importedFrom.clear();
    m_report->clear();
    syncDocument();
    status(tr("Opened %1").arg(m_doc->displayName()));
    m_validateSoon->start();
    return true;
}

QString MainWindow::formatRefusal(const QString &path) const
{
    // The editor reads formats 0.12 and 0.13 (SPEC §1.1). A file of another `kbl` gets the message yakbd gives for it (the
    // report's error at /kbl), else the editor's own.
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {}; // KblDocument::open says why
    const QJsonValue kbl = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("kbl"));
    if (!kbl.isString() || SchemaModel::versions().contains(kbl.toString()))
        return {}; // not JSON or no version: the document and the checks say what is wrong
    const QString cli = m_cli->formatMessage(path);
    return cli.isEmpty() ? tr("%1 is format %2. This editor reads formats %3.")
                               .arg(m_settings->fileName(path), kbl.toString(), SchemaModel::versions().join(QStringLiteral(", ")))
                         : tr("%1: %2").arg(m_settings->fileName(path), cli);
}

void MainWindow::importFile(const QString &format, const QString &path)
{
    if (!m_cli->available()) {
        const QString why = tr("Importing needs the yakbd tool: %1").arg(m_cli->problem());
        status(why);
        m_asker->error(this, why);
        return;
    }
    const QVariantMap f = m_cli->format(format);
    if (path.isEmpty()) {
        QString label;
        for (const QVariant &v : m_cli->importFormats())
            if (v.toMap().value(QStringLiteral("format")).toString() == format)
                label = v.toMap().value(QStringLiteral("label")).toString();
        auto then = [this, format](const QString &picked) {
            if (!picked.isEmpty())
                importFile(format, picked);
        };
        const QString title = tr("Import %1").arg(label);
        const QString start = m_settings->startFolder(QStringLiteral("open"));
        if (f.value(QStringLiteral("folder")).toBool()) {
            m_asker->folder(this, title, start, then);
            return;
        }
        const QString suffix = f.value(QStringLiteral("suffix")).toString();
        QStringList filters;
        if (format == QLatin1String("qmk"))
            filters << tr("QMK keymaps (keymap.json *.keymap.json)");
        else if (!suffix.isEmpty())
            filters << QStringLiteral("%1 (*%2)").arg(label, suffix);
        filters << tr("All files (*)");
        m_asker->openFile(this, title, start, filters, then);
        return;
    }
    m_settings->setLastFolder(m_settings->folderOf(path));
    if (format == QLatin1String("qmk")) {
        importKeymap(path);
        return;
    }
    m_report->clear();
    status(tr("Converting %1…").arg(m_settings->fileName(path)));
    m_cli->importLayout(path, false, {}, format);
}

void MainWindow::showAddTarget()
{
    if (!m_doc->loaded())
        return;
    QList<Asker::Choice> items;
    for (const QVariant &v : Cli::outputs()) {
        const QVariantMap o = v.toMap();
        const QString member = o.value(QStringLiteral("member")).toString();
        if (!m_doc->hasTarget(member))
            items << Asker::Choice{member, o.value(QStringLiteral("label")).toString(), o.value(QStringLiteral("needs")).toString()};
    }
    if (items.isEmpty()) {
        status(tr("The layout adds every output already"));
        return;
    }
    m_asker->choose(this, tr("Add Build Target"),
                    tr("Each target is a translation of the layout: it loses what the target cannot express (Problems "
                       "lists it) and has settings of its own."),
                    items, tr("Add"), [this](const QString &member) {
                        if (!member.isEmpty())
                            addTarget(member);
                    });
}

void MainWindow::addTarget(const QString &member)
{
    const QString label = m_cli->targetLabel(member);
    const QString before = m_doc->formatVersion();
    if (!m_doc->addTarget(member, tr("Add %1").arg(label)))
        return;
    const QString after = m_doc->formatVersion();
    showPage(member);
    if (Cli::isBuildTarget(member) && m_cli->hasTarget(member))
        m_cli->setTarget(member); // the next check is for it: Problems lists what it loses
    if (after != before)
        status(tr("Added %1; the file is now format %2 (%1 is new in %2, Edit › Undo goes back to %3)").arg(label, after, before));
    else
        status(tr("Added %1; its page holds its settings").arg(label));
}

void MainWindow::removeTarget(const QString &member)
{
    if (!m_doc->hasTarget(member))
        return;
    const QString label = m_cli->targetLabel(member);
    m_asker->confirm(this, tr("Remove Target"),
                     tr("Remove %1 from the layout? Its settings are deleted from the file (Edit › Undo brings them "
                        "back).").arg(label),
                     tr("Remove"), [this, member, label](bool yes) {
                         if (yes && m_doc->removeTarget(member, tr("Remove %1").arg(label)))
                             status(tr("Removed %1").arg(label));
                     });
}

void MainWindow::openRecent(const QString &path)
{
    guard([this, path] { openPath(path); });
}

void MainWindow::showOpenDialog()
{
    static const QStringList filters{tr("YAKBD layouts (*.kbl.json *.kbl*.json)")};
    m_asker->openFile(this, tr("Open Layout"), m_settings->startFolder(QStringLiteral("open")), filters, [this](const QString &path) {
        if (!path.isEmpty())
            openPath(path);
    });
}

void MainWindow::importKeymap(const QString &path)
{
    // The board (a QMK info.json, or a .kbl.json whose targets.qmk and host table the import takes), then, for an
    // info.json, the host's layout file. yakbd takes the keymap's own "layout" as the board's layout macro.
    m_asker->openFile(this, tr("Board of %1 (QMK info.json, or a .kbl.json)").arg(m_settings->fileName(path)),
                      m_settings->folderOf(path),
                      {tr("QMK board files (info.json keyboard.json *.json)"), tr("YAKBD layouts (*.kbl.json)"), tr("All files (*)")},
                      [this, path](const QString &board) {
                          if (board.isEmpty())
                              return;
                          QStringList extra{QStringLiteral("-board"), board};
                          auto run = [this, path](const QStringList &args) {
                              m_report->clear();
                              status(tr("Converting %1…").arg(m_settings->fileName(path)));
                              m_cli->importLayout(path, false, args, QStringLiteral("qmk"));
                          };
                          if (board.toLower().endsWith(QLatin1String(".kbl.json"))) {
                              run(extra);
                              return;
                          }
                          m_asker->openFile(this, tr("Layout of the Host the Keyboard Types On"), m_settings->folderOf(board),
                                            {tr("Keyboard layouts (*.klc *.dll *.keylayout *.kbl.json)"),
                                             tr("All files, XKB symbols files (*)")},
                                            [run, extra](const QString &host) {
                                                if (!host.isEmpty())
                                                    run(extra + QStringList{QStringLiteral("-host"), host});
                                            });
                      });
}

void MainWindow::exportAs(const QString &format)
{
    QVariantMap info;
    for (const QVariant &v : m_cli->exportFormats())
        if (v.toMap().value(QStringLiteral("format")).toString() == format)
            info = v.toMap();
    const QString suffix = info.value(QStringLiteral("suffix")).toString();
    QString base = m_doc->fileNameForCli();
    base.chop(int(qstrlen(".kbl.json")));
    if (info.value(QStringLiteral("folder")).toBool()) {
        // A kbdgen bundle is a folder: a new one named after the layout, inside the folder picked.
        m_asker->folder(this, tr("Folder for the %1").arg(info.value(QStringLiteral("label")).toString()),
                        m_settings->startFolder(QStringLiteral("export")), [this, format, base, suffix](const QString &folder) {
                            if (folder.isEmpty())
                                return;
                            m_settings->setOutputFolder(QStringLiteral("export"), folder);
                            m_problems->setChecked(true);
                            m_cli->exportLayout(format, QDir(folder).filePath(base + suffix));
                        });
        return;
    }
    m_asker->saveFile(this, tr("Export %1 As").arg(info.value(QStringLiteral("label")).toString()),
                      m_settings->startFolder(QStringLiteral("export")) + QLatin1Char('/') + base + suffix,
                      {QStringLiteral("%1 (*%2)").arg(info.value(QStringLiteral("filter")).toString(), suffix), tr("All files (*)")},
                      suffix.mid(suffix.lastIndexOf(QLatin1Char('.')) + 1), [this, format](const QString &path) {
                          if (path.isEmpty())
                              return;
                          m_settings->setOutputFolder(QStringLiteral("export"), m_settings->folderOf(path));
                          m_problems->setChecked(true);
                          m_cli->exportLayout(format, path);
                      });
}

void MainWindow::newLayout()
{
    m_doc->newDocument();
    m_report->clear();
    m_importedFrom.clear();
    syncDocument();
    showPage(QStringLiteral("keyboard"));
    status(tr("New layout from the template, with no target yet (Layout › Add Build Target…); choose Save As to name it"));
    m_validateSoon->start();
}

void MainWindow::closeLayout()
{
    m_validateSoon->stop();
    m_doc->close();
    m_report->clear();
    m_importedFrom.clear();
    syncDocument();
}

void MainWindow::guard(std::function<void()> action)
{
    if (!m_doc->loaded() || !m_doc->dirty()) {
        action();
        return;
    }
    m_asker->unsaved(this, m_doc->displayName(), [this, action](Asker::Unsaved answer) {
        if (answer == Asker::Unsaved::Save)
            saveThen(action);
        else if (answer == Asker::Unsaved::Discard)
            action();
    });
}

void MainWindow::saveThen(std::function<void()> action)
{
    if (m_doc->filePath().isEmpty()) {
        saveAs(std::move(action));
        return;
    }
    if (!m_doc->save()) {
        m_asker->error(this, m_doc->lastError());
        return;
    }
    m_report->dropImport(); // the import's report belonged to the converted file as it came
    status(tr("Saved %1").arg(m_doc->displayName()));
    if (action)
        action();
}

void MainWindow::saveAs(std::function<void()> then)
{
    const QString folder = m_settings->startFolder(
        QStringLiteral("saveAs"), m_doc->filePath().isEmpty() ? QString() : m_settings->folderOf(m_doc->filePath()));
    const QString suggested = folder + QLatin1Char('/') + m_doc->fileNameForCli();
    m_asker->saveFile(this, tr("Save Layout As"), suggested, {tr("YAKBD layouts (*.kbl.json)")}, QStringLiteral("kbl.json"),
                      [this, then](QString path) {
                          if (path.isEmpty())
                              return;
                          if (!path.endsWith(QLatin1String(".kbl.json"))) {
                              if (path.endsWith(QLatin1String(".json")))
                                  path.chop(5);
                              path += QStringLiteral(".kbl.json");
                          }
                          if (!m_doc->saveAs(path)) {
                              m_asker->error(this, m_doc->lastError());
                              return;
                          }
                          m_settings->addRecent(path);
                          m_settings->setLastFolder(m_settings->folderOf(path));
                          m_settings->setOutputFolder(QStringLiteral("saveAs"), m_settings->folderOf(path));
                          m_report->dropImport(); // the import's report belonged to the converted file as it came
                          m_importedFrom.clear();
                          syncDocument();
                          status(tr("Saved %1").arg(m_doc->displayName()));
                          if (then)
                              then();
                      });
}

void MainWindow::buildLayout(const QString &folder)
{
    status(tr("Building…"));
    m_cli->compile(folder);
}

void MainWindow::buildArchive(const QString &file)
{
    const QString label = m_cli->targetInfo().value(QStringLiteral("label")).toString();
    status(m_cli->target() == QLatin1String("windows") ? tr("Building the installer…") : tr("Building the %1 archive…").arg(label));
    m_cli->buildInstaller(file);
}

void MainWindow::showSettings()
{
    if (!m_settingsWindow)
        m_settingsWindow = new SettingsWindow(m_settings, m_cli, [this]() -> Asker & { return *m_asker; }, this);
    if (!m_settingsWindow->isVisible())
        m_settingsWindow->placeOver(this); // each time it opens: over this window, on its screen
    m_settingsWindow->show();
    m_settingsWindow->raise();
    m_settingsWindow->activateWindow();
}

void MainWindow::showAbout()
{
    auto *box = new QMessageBox(this);
    box->setObjectName(QStringLiteral("aboutBox"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowTitle(tr("About YAKBD Editor"));
    box->setIconPixmap(QApplication::windowIcon().pixmap(56, 56));
    box->setTextFormat(Qt::RichText);
    box->setText(QStringLiteral("<b>%1</b><br>%2").arg(tr("YAKBD Editor"), tr("Version %1").arg(m_settings->version())));
    box->setInformativeText(
        QStringLiteral("<p>%1</p><p>%2<br>%3</p><p>%4</p>")
            .arg(tr("Edits .kbl.json keyboard layouts. Checking, converting and building are done by the yakbd "
                    "command-line tool."),
                 tr("yakbd: %1").arg(m_cli->available() ? m_cli->version() : tr("not found")),
                 tr("Qt %1, style %2").arg(m_settings->qtVersion(), QApplication::style()->name()),
                 tr("MIT-0 licence. Uses Qt under the GNU LGPL v3, dynamically linked; see the NOTICE file. "
                    "<a href=\"https://github.com/yakbd\">github.com/yakbd</a>")));
    box->setTextInteractionFlags(Qt::TextBrowserInteraction);
    box->setStandardButtons(QMessageBox::Close);
    box->open();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_forceClose || !m_doc->loaded() || !m_doc->dirty()) {
        m_forceClose = false;
        if (m_settingsWindow)
            m_settingsWindow->close();
        event->accept();
        return;
    }
    event->ignore();
    guard([this] {
        m_forceClose = true;
        QTimer::singleShot(0, this, &QWidget::close); // not from inside this close event
    });
}

// ---------------------------------------------------------------------------------------------------------------
// Layout menu: what the picked target's commands are called, whether this yakbd has them, and where a build goes
// (a folder or one file, as the tool says in `targets -json`).

void MainWindow::createLayoutActions()
{
    auto make = [this](const QString &name, auto slot) {
        auto *a = new QAction(this);
        a->setObjectName(name);
        connect(a, &QAction::triggered, this, slot);
        addAction(a);
        return a;
    };
    m_pin = make(QStringLiteral("pinAction"), [this] { m_cli->pinDefaults(); });
    m_derive = make(QStringLiteral("deriveAction"), [this] {
        showPage(QStringLiteral("touch"));
        m_cli->deriveTouch();
    });
    m_derive->setText(tr("&Derive Touch Layout from Hardware"));
    m_compile = make(QStringLiteral("compileAction"), [this] { build(); });
    m_compile->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    m_installer = make(QStringLiteral("installerAction"), [this] { buildInstaller(); });
    m_installer->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+B")));
    m_langIdAuto = make(QStringLiteral("langIdAutoAction"), [this] {
        const QString source = m_importedFrom;
        auto run = [this, source] {
            status(tr("Converting %1…").arg(m_settings->fileName(source)));
            // Saving first ends the import (m_importedFrom empty); a file opened while the check ends wins.
            auto import = [this, source, shown = m_importedFrom] {
                if (m_importedFrom != shown)
                    return;
                m_report->clear();
                m_cli->importLayout(source, true);
            };
            // A running check ends first (the Fix stays offered while the panel checks).
            if (m_cli->busy())
                connect(m_cli, &Cli::finished, this, import,
                        Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
            else
                import();
        };
        // Edits made since the import would be lost: the unsaved-changes guard asks first.
        if (m_doc->canUndo())
            guard(run);
        else
            run();
    });
    m_langIdAuto->setText(tr("Pick the Language from the Layout"));
    m_langIdAuto->setEnabled(false);
    m_targetGroup = new QActionGroup(this);
    m_targetGroup->setExclusive(true);

    // Checks the document shortly after it changes, so the Problems panel stays current.
    m_validateSoon = new QTimer(this);
    m_validateSoon->setObjectName(QStringLiteral("validateSoon"));
    m_validateSoon->setSingleShot(true);
    m_validateSoon->setInterval(600);
    connect(m_validateSoon, &QTimer::timeout, this, &MainWindow::validateSoon);
}

void MainWindow::rebuildTargetMenu()
{
    if (!m_targetMenu)
        return;
    m_targetMenu->clear();
    qDeleteAll(m_targetGroup->actions());
    for (const QVariant &v : m_cli->addedTargets()) {
        const QVariantMap t = v.toMap();
        const QString name = t.value(QStringLiteral("name")).toString();
        auto *a = new QAction(t.value(QStringLiteral("label")).toString(), m_targetGroup);
        a->setObjectName(QStringLiteral("target_") + name);
        a->setData(name);
        a->setCheckable(true);
        connect(a, &QAction::triggered, this, [this, name] { m_cli->setTarget(name); });
        m_targetMenu->addAction(a);
    }
    m_targetMenu->setEnabled(!m_targetGroup->actions().isEmpty());
    syncLayout();
}

void MainWindow::syncLayout()
{
    if (!m_pin)
        return;
    // Build, Pin and Build Installer act on the picked target among the file's added build targets; none: off.
    const QVariantMap info = m_cli->targetInfo();
    const QString label = info.value(QStringLiteral("label")).toString();
    const bool none = m_cli->target().isEmpty();
    const bool windows = m_cli->target() == QLatin1String("windows");
    m_pin->setText(none ? tr("&Pin Defaults") : tr("&Pin %1 Defaults").arg(label));
    m_compile->setText(none ? tr("&Build Layout…") : windows ? tr("&Build Layout DLLs…") : tr("&Build %1 Layout…").arg(label));
    m_installer->setText(none ? tr("Build &Installer or Archive…") : windows ? tr("Build &Installer…") : tr("Build %1 &Archive…").arg(label));
    const QString why = none && m_doc->loaded() ? tr("The layout adds no build target yet: Layout › Add Build Target…") : QString();
    for (QAction *a : {m_pin, m_compile, m_installer})
        a->setToolTip(why);
    const bool can = m_doc->loaded() && m_cli->available() && !m_cli->busy();
    m_validate->setEnabled(can);
    m_compile->setEnabled(can && !none);
    m_pin->setEnabled(can && !none && info.value(QStringLiteral("pin"), true).toBool());
    m_installer->setEnabled(can && !none && info.value(QStringLiteral("installer"), true).toBool());
    m_derive->setEnabled(can && !m_cli->deriveTarget().isEmpty() && !m_doc->exists(QStringLiteral("/touch"))
                         && m_doc->countAt(QStringLiteral("/hardware/layers")) > 0);
    // Not off while a check runs: the import waits for it.
    m_langIdAuto->setEnabled(m_doc->loaded() && m_cli->available() && m_langIdAutoOffered && !m_importedFrom.isEmpty()
                             && m_report->hasNote());
    for (QAction *a : m_targetGroup->actions())
        a->setChecked(a->data().toString() == m_cli->target());
    if (m_targetMenu)
        m_targetMenu->setEnabled(!m_targetGroup->actions().isEmpty());
    m_addTarget->setEnabled(m_doc->loaded());
    const QString page = currentPageKey();
    const bool removable = m_doc->loaded() && m_doc->hasTarget(page);
    m_removeTarget->setEnabled(removable);
    m_removeTarget->setText(removable ? tr("&Remove %1…").arg(m_cli->targetLabel(page)) : tr("&Remove Target…"));
    if (m_exportMenu)
        m_exportMenu->setEnabled(can && !m_exportMenu->isEmpty());
    if (m_importMenu)
        m_importMenu->setEnabled(m_cli->available() && !m_cli->busy() && !m_importMenu->isEmpty());
}

void MainWindow::build()
{
    const QVariantMap info = m_cli->targetInfo();
    const QString label = info.value(QStringLiteral("label")).toString();
    const bool windows = m_cli->target() == QLatin1String("windows");
    const bool toFolder = info.value(QStringLiteral("compileOutput")).toString() != QLatin1String("file");
    auto done = [this, toFolder](const QString &path) {
        if (path.isEmpty())
            return;
        m_settings->setOutputFolder(QStringLiteral("build"), toFolder ? path : m_settings->folderOf(path));
        buildLayout(path);
    };
    if (toFolder) {
        m_asker->folder(this, windows ? tr("Folder for the Layout DLLs") : tr("Folder for the %1 Layout").arg(label),
                        m_settings->startFolder(QStringLiteral("build")), done);
        return;
    }
    const QString suffix = info.value(QStringLiteral("compileSuffix")).toString();
    QString base = m_doc->fileNameForCli();
    base.chop(int(qstrlen(".kbl.json")));
    const QString folder = m_settings->startFolder(QStringLiteral("build"));
    const QString filter = info.value(QStringLiteral("compileFilter")).toString();
    m_asker->saveFile(this, tr("Save the %1 Layout As").arg(label),
                      folder + QLatin1Char('/') + base + suffix,
                      {suffix.isEmpty() ? tr("All files (*)")
                                        : QStringLiteral("%1 (*%2)").arg(filter.isEmpty() ? tr("Files") : filter, suffix)},
                      suffix.mid(1), done);
}

void MainWindow::buildInstaller()
{
    const QVariantMap info = m_cli->targetInfo();
    const bool windows = m_cli->target() == QLatin1String("windows");
    const QString suffix = info.value(QStringLiteral("installerSuffix")).toString();
    const QString filter = info.value(QStringLiteral("installerFilter")).toString();
    QString base = m_doc->fileNameForCli();
    base.chop(int(qstrlen(".kbl.json")));
    const QString folder = m_settings->startFolder(QStringLiteral("installer"));
    m_asker->saveFile(this,
                      windows ? tr("Save Installer As")
                              : tr("Save %1 Archive As").arg(info.value(QStringLiteral("label")).toString()),
                      folder + QLatin1Char('/') + base + suffix,
                      {suffix.isEmpty() ? tr("All files (*)")
                                        : QStringLiteral("%1 (*%2)").arg(filter.isEmpty() ? tr("Files") : filter, suffix)},
                      suffix.mid(1), [this](const QString &path) {
                          if (!path.isEmpty()) {
                              m_settings->setOutputFolder(QStringLiteral("installer"), m_settings->folderOf(path));
                              buildArchive(path);
                          }
                      });
}

void MainWindow::validateSoon()
{
    if (!m_doc->loaded() || !m_cli->available())
        return;
    if (m_cli->busy())
        m_validateSoon->start();
    else
        m_cli->validate();
}

} // namespace kbl
