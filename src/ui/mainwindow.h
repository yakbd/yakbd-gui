// The editor's main window (Qt Widgets). For now a bare stub so the app links; the shell (actions, menus,
// navigation, pages) and the Layout menu flows come next.
#pragma once

#include <QMainWindow>

namespace kbl {

class AppSettings;
class Cli;
class KblDocument;
class ReportModel;
class SchemaModel;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(KblDocument *doc, ReportModel *report, SchemaModel *schema, Cli *cli, AppSettings *settings,
               QWidget *parent = nullptr);

    // Opens a .kbl.json layout (conversion of other formats comes with the shell).
    bool openPath(const QString &path);
    // Build and Build Installer/Archive for the picked target (the dialogs call these; so does --build).
    void buildLayout(const QString &folder);
    void buildArchive(const QString &file);

private:
    KblDocument *m_doc;
    ReportModel *m_report;
    SchemaModel *m_schema; // the generated forms
    Cli *m_cli;
    AppSettings *m_settings; // recent files, the Settings window
};

} // namespace kbl
