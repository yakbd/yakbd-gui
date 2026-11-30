#include "updatebar.h"

#include "icons.h"
#include "platform.h"
#include "updatecheck.h"

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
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
    m_download = new QPushButton(tr("Download"), this);
    m_download->setObjectName(QStringLiteral("updateDownload"));
    m_download->setAccessibleDescription(tr("Opens the release page in the browser"));
    connect(m_download, &QPushButton::clicked, check, &UpdateCheck::download);
    row->addWidget(m_download);
    m_dismiss = new QPushButton(this);
    m_dismiss->setObjectName(QStringLiteral("updateDismiss"));
    connect(m_dismiss, &QPushButton::clicked, check, &UpdateCheck::dismiss);
    row->addWidget(m_dismiss);
    connect(check, &UpdateCheck::stateChanged, this, &UpdateBar::sync);
    sync();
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
    }
    const bool newer = m_check->state() == UpdateCheck::State::Newer;
    m_text->setText(text);
    m_download->setVisible(newer);
    m_dismiss->setText(newer ? tr("Dismiss") : tr("Close"));
    m_dismiss->setVisible(m_check->state() != UpdateCheck::State::Checking);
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
