#include "mainwindow.h"

#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"

namespace kbl {

MainWindow::MainWindow(KblDocument *doc, ReportModel *report, SchemaModel *schema, Cli *cli, AppSettings *settings,
                       QWidget *parent)
    : QMainWindow(parent), m_doc(doc), m_report(report), m_schema(schema), m_cli(cli), m_settings(settings)
{
    setWindowTitle(QStringLiteral("YAKBD Editor"));
    resize(1100, 720);
}

bool MainWindow::openPath(const QString &path)
{
    if (!m_doc->open(path))
        return false;
    m_report->clear();
    setWindowTitle(m_doc->displayName() + QStringLiteral(" - YAKBD Editor"));
    return true;
}

void MainWindow::buildLayout(const QString &folder)
{
    m_cli->compile(folder);
}

void MainWindow::buildArchive(const QString &file)
{
    m_cli->buildInstaller(file);
}

} // namespace kbl
