#include "updatebar.h"

#include "icons.h"
#include "platform.h"
#include "updatecheck.h"

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QDir>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>

namespace kbl {

UpdateBar::UpdateBar(UpdateCheck *check, QWidget *parent) : QFrame(parent), m_check(check)
{
    setObjectName(QStringLiteral("updateBar"));
    setAccessibleName(tr("Update"));
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(12, 6, 8, 6);
    m_iconSlot = new QWidget(this);
    m_iconSlot->setFixedSize(20, 20);
    row->addWidget(m_iconSlot);
    row->addSpacing(4);
    m_text = new QLabel(this);
    m_text->setObjectName(QStringLiteral("updateText"));
    m_text->setWordWrap(true);
    m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    row->addWidget(m_text, 1);
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("updateProgress"));
    m_progress->setAccessibleName(tr("Download progress"));
    m_progress->setTextVisible(false);
    m_progress->setFixedWidth(160);
    row->addWidget(m_progress);
    const auto button = [this, row](const QString &name, auto slot) {
        auto *b = new QPushButton(this);
        b->setObjectName(name);
        connect(b, &QPushButton::clicked, m_check, slot);
        row->addWidget(b);
        return b;
    };
    m_download = button(QStringLiteral("updateDownload"), &UpdateCheck::download);
    m_install = button(QStringLiteral("updateInstall"), &UpdateCheck::install);
    m_folder = button(QStringLiteral("updateFolder"), &UpdateCheck::showInFolder);
    m_folder->setText(tr("Show in folder"));
    m_page = button(QStringLiteral("updatePage"), &UpdateCheck::openReleasePage);
    m_page->setText(tr("Open release page"));
    m_page->setAccessibleDescription(tr("Opens the release page in the browser"));
    m_cancel = button(QStringLiteral("updateCancel"), &UpdateCheck::cancelDownload);
    m_cancel->setText(tr("Cancel"));
    m_dismiss = new QPushButton(this);
    m_dismiss->setObjectName(QStringLiteral("updateDismiss"));
    connect(m_dismiss, &QPushButton::clicked, check, &UpdateCheck::dismiss);
    row->addWidget(m_dismiss);
    connect(check, &UpdateCheck::stateChanged, this, &UpdateBar::sync);
    connect(check, &UpdateCheck::progressChanged, this, &UpdateBar::syncProgress);
    sync();
}

void UpdateBar::syncProgress()
{
    const UpdateCheck::Download d = m_check->downloadInfo();
    if (m_check->state() != UpdateCheck::State::Downloading)
        return;
    const QLocale locale;
    if (d.size > 0) {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(qBound(qint64(0), d.received * 1000 / d.size, qint64(1000))));
        m_text->setText(tr("Downloading YAKBD Editor %1… %2 of %3")
                            .arg(m_check->result().latest, locale.formattedDataSize(d.received),
                                 locale.formattedDataSize(d.size)));
    } else {
        m_progress->setRange(0, 0); // busy until yakbd says the size
        m_text->setText(tr("Downloading YAKBD Editor %1…").arg(m_check->result().latest));
    }
}

void UpdateBar::sync()
{
    const UpdateCheck::Result r = m_check->result();
    QString text;
    switch (m_check->state()) {
    case UpdateCheck::State::Idle:
        break;
    case UpdateCheck::State::Checking:
        text = tr("Checking for updates…");
        break;
    case UpdateCheck::State::Newer:
        text = tr("YAKBD Editor %1 is available. This is %2.").arg(r.latest, r.current);
        break;
    case UpdateCheck::State::UpToDate:
        text = tr("YAKBD Editor %1 is up to date.").arg(r.current);
        break;
    case UpdateCheck::State::Failed:
        text = tr("Could not check for updates: %1").arg(r.error);
        break;
    case UpdateCheck::State::Downloading:
        text = tr("Downloading YAKBD Editor %1…").arg(r.latest);
        break;
    case UpdateCheck::State::Downloaded:
        text = tr("YAKBD Editor %1 is downloaded: %2").arg(r.latest, QDir::toNativeSeparators(m_check->downloadInfo().file));
        break;
    case UpdateCheck::State::DownloadFailed:
        text = tr("Could not download YAKBD Editor %1: %2").arg(r.latest, r.error);
        break;
    }
    const UpdateCheck::State s = m_check->state();
    const bool newer = s == UpdateCheck::State::Newer;
    m_text->setText(text);
    m_download->setVisible(newer);
    m_download->setText(m_check->downloads() ? tr("Download and install") : tr("Download"));
    m_download->setAccessibleDescription(m_check->downloads() ? tr("Downloads the new version into your Downloads folder")
                                                              : tr("Opens the release page in the browser"));
    m_progress->setVisible(s == UpdateCheck::State::Downloading);
    m_cancel->setVisible(s == UpdateCheck::State::Downloading);
    m_install->setVisible(s == UpdateCheck::State::Downloaded);
    m_install->setText(m_check->downloadInfo().kind == QLatin1String("appimage") ? tr("Start the new version")
                                                                                 : tr("Install now"));
    m_install->setAccessibleDescription(tr("Closes the editor after asking to save, and starts the new version"));
    m_folder->setVisible(s == UpdateCheck::State::Downloaded);
    m_page->setVisible(s == UpdateCheck::State::DownloadFailed);
    m_dismiss->setText(newer ? tr("Dismiss") : tr("Close"));
    m_dismiss->setVisible(s != UpdateCheck::State::Checking && s != UpdateCheck::State::Downloading);
    syncProgress();
    setVisible(!text.isEmpty());
}

// A band in a tint of the accent colour with a line below; high contrast: the window colour with a text-coloured
// line. Palette colours only (light, dark, contrast themes).
void UpdateBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QPalette pal = palette();
    const QColor window = pal.color(QPalette::Window).alpha() == 255 ? pal.color(QPalette::Window)
                                                                      : QGuiApplication::palette().color(QPalette::Window);
    QColor fill = window, line = pal.color(QPalette::WindowText);
    if (!ui::highContrast()) {
        const QColor accent = pal.color(QPalette::Highlight);
        const qreal a = 0.16;
        fill = QColor::fromRgbF(window.redF() * (1 - a) + accent.redF() * a, window.greenF() * (1 - a) + accent.greenF() * a,
                                window.blueF() * (1 - a) + accent.blueF() * a);
        line = accent;
    }
    p.fillRect(rect(), fill);
    p.fillRect(QRect(0, height() - 1, width(), 1), line);
    const QRect icon = m_iconSlot->geometry();
    p.drawPixmap(icon, ui::tintedPixmap(QStringLiteral("info_20_regular"), icon.size(), pal.color(QPalette::WindowText),
                                        devicePixelRatioF()));
}

} // namespace kbl
