#include "titlebar.h"

#include "icons.h"

#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QPainter>
#include <QAccessibilityHints>
#include <QStyleHints>

namespace kbl::ui {

static const QString kMaximize = QStringLiteral("maximize_16_regular");
static const QString kRestore = QStringLiteral("square_multiple_16_regular");

CaptionButton::CaptionButton(const QString &iconName, bool close, QWidget *parent)
    : QAbstractButton(parent), m_iconName(iconName), m_close(close)
{
    setFocusPolicy(Qt::NoFocus); // the system keys (Alt+Space, Alt+F4) reach these commands from the keyboard
    setAttribute(Qt::WA_Hover);
}

void CaptionButton::setIconName(const QString &name)
{
    m_iconName = name;
    update();
}

QSize CaptionButton::sizeHint() const
{
    return {46, 32};
}

void CaptionButton::enterEvent(QEnterEvent *e)
{
    m_hover = true;
    update();
    QAbstractButton::enterEvent(e);
}

void CaptionButton::leaveEvent(QEvent *e)
{
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(e);
}

void CaptionButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QPalette &pal = palette();
    const bool highContrast = QGuiApplication::styleHints()->accessibility()->contrastPreference()
                              == Qt::ContrastPreference::HighContrast;
    QColor fg = pal.color(isActiveWindow() ? QPalette::Active : QPalette::Inactive, QPalette::WindowText);
    if (!isActiveWindow() && !m_hover)
        fg = pal.color(QPalette::Disabled, QPalette::WindowText);
    if (m_hover || isDown()) {
        QColor bg;
        if (highContrast) {
            bg = pal.color(QPalette::Highlight);
            fg = pal.color(QPalette::HighlightedText);
        } else if (m_close) {
            // Windows' own caption Close colours (hover, pressed) with a white glyph.
            bg = isDown() ? QColor(0xC4, 0x2B, 0x1C).lighter(115) : QColor(0xC4, 0x2B, 0x1C);
            fg = Qt::white;
        } else {
            bg = pal.color(QPalette::WindowText);
            bg.setAlphaF(isDown() ? 0.06 : 0.1);
        }
        p.fillRect(rect(), bg);
    }
    const QPixmap pm = tintedPixmap(m_iconName, QSize(16, 16), fg, devicePixelRatioF());
    const QRect r(QPoint((width() - 16) / 2, (height() - 16) / 2), QSize(16, 16));
    p.drawPixmap(r, pm);
}

TitleBar::TitleBar(QWidget *window, QMenuBar *menus) : QWidget(window), m_window(window), m_menus(menus)
{
    setObjectName(QStringLiteral("titleBar"));
    setAttribute(Qt::WA_StyledBackground, false);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(10, 0, 0, 0);
    row->setSpacing(6);
    m_icon = new QLabel(this);
    m_icon->setObjectName(QStringLiteral("titleBarIcon"));
    m_icon->setAccessibleName(tr("System menu"));
    row->addWidget(m_icon, 0, Qt::AlignVCenter);
    menus->setParent(this);
    menus->setNativeMenuBar(false);
    row->addWidget(menus, 0, Qt::AlignVCenter);
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("titleBarTitle"));
    m_title->setMinimumWidth(1); // long names elide by clipping instead of widening the window
    m_title->setContentsMargins(8, 0, 8, 0);
    row->addWidget(m_title, 1, Qt::AlignVCenter);
    m_min = new CaptionButton(QStringLiteral("subtract_16_regular"), false, this);
    m_min->setObjectName(QStringLiteral("minimizeButton"));
    m_min->setAccessibleName(tr("Minimize"));
    m_max = new CaptionButton(kMaximize, false, this);
    m_max->setObjectName(QStringLiteral("maximizeButton"));
    m_close = new CaptionButton(QStringLiteral("dismiss_16_regular"), true, this);
    m_close->setObjectName(QStringLiteral("closeButton"));
    m_close->setAccessibleName(tr("Close"));
    for (CaptionButton *b : {m_min, m_max, m_close})
        row->addWidget(b, 0, Qt::AlignTop);
    connect(m_min, &QAbstractButton::clicked, window, &QWidget::showMinimized);
    connect(m_max, &QAbstractButton::clicked, window, [window] {
        window->isMaximized() ? window->showNormal() : window->showMaximized();
    });
    connect(m_close, &QAbstractButton::clicked, window, &QWidget::close);
    window->installEventFilter(this);
    sync();
}

QString TitleBar::displayTitle(const QWidget *window)
{
    QString t = window->windowTitle();
    t.replace(QStringLiteral("[*]"), window->isWindowModified() ? QStringLiteral("*") : QString());
    return t;
}

bool TitleBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window) {
        switch (event->type()) {
        case QEvent::WindowTitleChange:
        case QEvent::ModifiedChange:
        case QEvent::WindowStateChange:
        case QEvent::ActivationChange:
        case QEvent::WindowIconChange:
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
            sync();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TitleBar::sync()
{
    const QString title = displayTitle(m_window);
    m_title->setText(title);
    QPalette pal = m_title->palette();
    pal.setColor(QPalette::WindowText, palette().color(m_window->isActiveWindow() ? QPalette::Active : QPalette::Disabled,
                                                       QPalette::WindowText));
    m_title->setPalette(pal);
    const QIcon icon = m_window->windowIcon().isNull() ? QApplication::windowIcon() : m_window->windowIcon();
    m_icon->setPixmap(icon.pixmap(QSize(16, 16), devicePixelRatioF()));
    const bool maximized = m_window->isMaximized();
    m_max->setIconName(maximized ? kRestore : kMaximize);
    m_max->setAccessibleName(maximized ? tr("Restore") : tr("Maximize"));
    for (CaptionButton *b : {m_min, m_max, m_close})
        b->update();
}

} // namespace kbl::ui
