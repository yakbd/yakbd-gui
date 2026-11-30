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
#include <QScreen>
#include <QScrollArea>
#include <QWindow>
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
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setFocusPolicy(Qt::NoFocus); // Tab goes to the controls; the area scrolls to the focused one
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);
    m_content = new QWidget(scroll);
    auto *layout = new QVBoxLayout(m_content);

    // Appearance
    layout->addWidget(heading(tr("Appearance"), m_content));
    m_appearance = new QButtonGroup(this);
    const QString labels[] = {tr("Follow the system"), tr("Light"), tr("Dark")};
    for (int i = 0; i < 3; ++i) {
        auto *b = new QRadioButton(labels[i], m_content);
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
    layout->addWidget(heading(tr("Command-line tool"), m_content));
    layout->addWidget(note(tr("The editor asks yakbd to check, convert and build layouts. It uses the copy next to the "
                              "editor, or the one on the PATH, unless you choose one here."), m_content));
    auto *row = new QHBoxLayout;
    m_cliPath = new QLineEdit(m_content);
    m_cliPath->setObjectName(QStringLiteral("cliPath"));
    m_cliPath->setPlaceholderText(tr("automatic"));
    m_cliPath->setAccessibleName(tr("Path of yakbd"));
    connect(m_cliPath, &QLineEdit::editingFinished, this, [this] { m_settings->setCliPath(m_cliPath->text().trimmed()); });
    row->addWidget(m_cliPath, 1);
    auto *choose = new QPushButton(tr("Choose…"), m_content);
    connect(choose, &QPushButton::clicked, this, [this] {
        m_asker().openFile(this, tr("Choose the yakbd Program"), m_settings->folderOf(m_cli->program()), {},
                           [this](const QString &path) {
                               if (!path.isEmpty())
                                   m_settings->setCliPath(path);
                           });
    });
    row->addWidget(choose);
    m_automatic = new QPushButton(tr("Automatic"), m_content);
    connect(m_automatic, &QPushButton::clicked, this, [this] { m_settings->setCliPath(QString()); });
    row->addWidget(m_automatic);
    layout->addLayout(row);
    m_cliState = new QLabel(m_content);
    m_cliState->setObjectName(QStringLiteral("cliState"));
    m_cliState->setWordWrap(true);
    m_cliState->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_cliState);
    connect(settings, &AppSettings::cliPathChanged, this, &SettingsWindow::syncCli);
    connect(cli, &Cli::programChanged, this, &SettingsWindow::syncCli);

    // Updates
    layout->addSpacing(12);
    layout->addWidget(heading(tr("Updates"), m_content));
    auto *updates = new QCheckBox(tr("Check for updates automatically"), m_content);
    updates->setObjectName(QStringLiteral("checkUpdates"));
    updates->setChecked(settings->checkUpdates());
    connect(updates, &QCheckBox::toggled, settings, &AppSettings::setCheckUpdates);
    connect(settings, &AppSettings::checkUpdatesChanged, updates,
            [updates, settings] { updates->setChecked(settings->checkUpdates()); });
    layout->addWidget(updates);
    layout->addWidget(note(tr("Once a day, at start, the editor asks yakbd whether a newer editor release exists. yakbd "
                              "fetches one small file from GitHub; nothing about you or your layouts is sent. Help › "
                              "Check for Updates… checks at any time."), m_content));

    layout->addStretch(1);
    scroll->setWidget(m_content);
    syncCli();
}

void SettingsWindow::placeOver(const QWidget *anchor)
{
    const QScreen *screen = anchor && anchor->screen() ? anchor->screen() : this->screen();
    if (!screen)
        return;
    // The content's own height at the width it gets (wrapped notes grow taller as the window narrows); a scroll
    // area's size hint is capped at a few lines, so it is not asked.
    const int width = qMax(minimumWidth(), m_content->sizeHint().width());
    QLayout *l = m_content->layout();
    const int height = l->hasHeightForWidth() ? l->totalHeightForWidth(width) : m_content->sizeHint().height();
    // The frame (title bar, borders) is known once the native window exists; offscreen it is none.
    winId();
    const QMargins frame = windowHandle() ? windowHandle()->frameMargins() : QMargins();
    const QRect over = anchor ? anchor->frameGeometry() : screen->availableGeometry();
    setGeometry(fit(QSize(width, height), over, screen->availableGeometry(), frame));
}

QRect SettingsWindow::fit(QSize wanted, const QRect &anchor, const QRect &available, const QMargins &frame)
{
    const QRect room = available.marginsRemoved(frame);
    const QSize size = wanted.boundedTo(room.size()).expandedTo(QSize(1, 1));
    QRect r(QPoint(), size);
    r.moveCenter(anchor.center());
    r.moveLeft(qBound(room.left(), r.left(), room.right() - size.width() + 1));
    r.moveTop(qBound(room.top(), r.top(), room.bottom() - size.height() + 1));
    return r;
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
