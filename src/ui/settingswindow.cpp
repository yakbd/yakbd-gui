#include "settingswindow.h"

#include "appsettings.h"
#include "asker.h"
#include "cli.h"
#include "ui.h"

#include <QButtonGroup>
#include <QFormLayout>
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

    // Targets that build on a prebuilt YAKBD runtime (the Android on-screen keyboard, iOS): where it is.
    layout->addSpacing(12);
    m_runtimesHeading = heading(tr("Runtimes"), this);
    layout->addWidget(m_runtimesHeading);
    m_runtimesNote = note(tr("On-screen keyboards are built on a prebuilt YAKBD keyboard runtime: an app (Android) or a "
                             "source folder (iOS) that the build puts your layout into."), this);
    layout->addWidget(m_runtimesNote);
    m_runtimes = new QFormLayout;
    layout->addLayout(m_runtimes);
    layout->addStretch(1);
    connect(cli, &Cli::programChanged, this, &SettingsWindow::rebuildRuntimes);
    connect(settings, &AppSettings::runtimesChanged, this, [this] {
        for (auto *field : findChildren<QLineEdit *>())
            if (field->objectName().startsWith(QLatin1String("runtime_")))
                field->setText(m_cli->runtimeFor(field->objectName().mid(8)));
    });
    syncCli();
    rebuildRuntimes();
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

void SettingsWindow::rebuildRuntimes()
{
    while (m_runtimes->rowCount() > 0)
        m_runtimes->removeRow(0);
    int shown = 0;
    for (const QVariant &v : m_cli->targets()) {
        const QVariantMap t = v.toMap();
        const QString kind = t.value(QStringLiteral("runtime")).toString();
        if (kind.isEmpty())
            continue;
        ++shown;
        const QString name = t.value(QStringLiteral("name")).toString();
        const QString label = t.value(QStringLiteral("label")).toString();
        auto *row = new QWidget(this);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        auto *field = new QLineEdit(m_cli->runtimeFor(name), row);
        field->setObjectName(QStringLiteral("runtime_") + name);
        field->setPlaceholderText(kind == QLatin1String("folder") ? tr("runtime folder") : tr("runtime file"));
        field->setAccessibleName(tr("Runtime for %1").arg(label));
        connect(field, &QLineEdit::editingFinished, this, [this, name, field] { m_cli->setRuntime(name, field->text().trimmed()); });
        h->addWidget(field, 1);
        auto *choose = new QPushButton(tr("Choose…"), row);
        connect(choose, &QPushButton::clicked, this, [this, name, kind] {
            auto done = [this, name](const QString &path) {
                if (!path.isEmpty())
                    m_cli->setRuntime(name, path);
            };
            const QString start = m_settings->folderOf(m_cli->runtimeFor(name));
            if (kind == QLatin1String("folder"))
                m_asker().folder(this, tr("Choose the Runtime Folder"), start, done);
            else
                m_asker().openFile(this, tr("Choose the Runtime"), start, {}, done);
        });
        h->addWidget(choose);
        m_runtimes->addRow(label, row);
    }
    m_runtimesHeading->setVisible(shown > 0);
    m_runtimesNote->setVisible(shown > 0);
}

} // namespace kbl
