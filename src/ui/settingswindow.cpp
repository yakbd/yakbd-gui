#include "settingswindow.h"

#include "appsettings.h"
#include "asker.h"
#include "cli.h"
#include "ui.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace kbl {

namespace {

QLabel *heading(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setFont(ui::font(ui::Subtitle));
    return l;
}

QLabel *note(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    l->setForegroundRole(QPalette::PlaceholderText);
    return l;
}

const char *const appearances[] = {"system", "light", "dark"};

} // namespace

SettingsWindow::SettingsWindow(AppSettings *settings, Cli *cli, std::function<Asker &()> asker, QWidget *parent)
    : QWidget(parent, Qt::Window), m_settings(settings), m_cli(cli), m_asker(std::move(asker))
{
    setObjectName(QStringLiteral("settingsWindow"));
    setWindowTitle(settings->platform() == QLatin1String("macos") ? tr("Settings") : tr("Preferences"));
    setMinimumWidth(520);
    auto *layout = new QVBoxLayout(this);

    // Appearance
    layout->addWidget(heading(tr("Appearance"), this));
    m_appearance = new QButtonGroup(this);
    const QString labels[] = {tr("Follow the system"), tr("Light"), tr("Dark")};
    for (int i = 0; i < 3; ++i) {
        auto *b = new QRadioButton(labels[i], this);
        b->setObjectName(QStringLiteral("appearance_") + QLatin1String(appearances[i]));
        m_appearance->addButton(b, i);
        layout->addWidget(b);
    }
    connect(m_appearance, &QButtonGroup::idClicked, this,
            [this](int id) { m_settings->setAppearance(QLatin1String(appearances[id])); });
    connect(settings, &AppSettings::appearanceChanged, this, &SettingsWindow::syncAppearance);
    syncAppearance();

    // The command-line tool
    layout->addSpacing(12);
    layout->addWidget(heading(tr("Command-line tool"), this));
    layout->addWidget(note(tr("The editor asks yakbd to check, convert and build layouts. It uses the copy next to the "
                              "editor, or the one on the PATH, unless you choose one here."), this));
    auto *row = new QHBoxLayout;
    m_cliPath = new QLineEdit(this);
    m_cliPath->setObjectName(QStringLiteral("cliPath"));
    m_cliPath->setPlaceholderText(tr("automatic"));
    m_cliPath->setAccessibleName(tr("Path of yakbd"));
    connect(m_cliPath, &QLineEdit::editingFinished, this, [this] { m_settings->setCliPath(m_cliPath->text().trimmed()); });
    row->addWidget(m_cliPath, 1);
    auto *choose = new QPushButton(tr("Choose…"), this);
    connect(choose, &QPushButton::clicked, this, [this] {
        m_asker().openFile(this, tr("Choose the yakbd Program"), m_settings->folderOf(m_cli->program()), {},
                           [this](const QString &path) {
                               if (!path.isEmpty())
                                   m_settings->setCliPath(path);
                           });
    });
    row->addWidget(choose);
    m_automatic = new QPushButton(tr("Automatic"), this);
    connect(m_automatic, &QPushButton::clicked, this, [this] { m_settings->setCliPath(QString()); });
    row->addWidget(m_automatic);
    layout->addLayout(row);
    m_cliState = new QLabel(this);
    m_cliState->setObjectName(QStringLiteral("cliState"));
    m_cliState->setWordWrap(true);
    m_cliState->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_cliState);
    connect(settings, &AppSettings::cliPathChanged, this, &SettingsWindow::syncCli);
    connect(cli, &Cli::programChanged, this, &SettingsWindow::syncCli);

    // Updates
    layout->addSpacing(12);
    layout->addWidget(heading(tr("Updates"), this));
    auto *updates = new QCheckBox(tr("Check for updates automatically"), this);
    updates->setObjectName(QStringLiteral("checkUpdates"));
    updates->setChecked(settings->checkUpdates());
    connect(updates, &QCheckBox::toggled, settings, &AppSettings::setCheckUpdates);
    connect(settings, &AppSettings::checkUpdatesChanged, updates,
            [updates, settings] { updates->setChecked(settings->checkUpdates()); });
    layout->addWidget(updates);
    layout->addWidget(note(tr("Once a day, at start, the editor asks yakbd whether a newer editor release exists. yakbd "
                              "fetches one small file from GitHub; nothing about you or your layouts is sent. Help › "
                              "Check for Updates… checks at any time."), this));

    layout->addStretch(1);
    syncCli();
}

void SettingsWindow::syncAppearance()
{
    const QString a = m_settings->appearance();
    for (int i = 0; i < 3; ++i)
        if (a == QLatin1String(appearances[i]))
            m_appearance->button(i)->setChecked(true);
}

void SettingsWindow::syncCli()
{
    if (!m_cliPath->hasFocus())
        m_cliPath->setText(m_settings->cliPath());
    m_automatic->setEnabled(!m_settings->cliPath().isEmpty());
    m_cliState->setText(m_cli->available()
                            ? tr("Using yakbd %1 at %2").arg(m_cli->version(), m_settings->nativePath(m_cli->program()))
                            : m_cli->problem());
}

} // namespace kbl
