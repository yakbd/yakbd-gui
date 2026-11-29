// Windows window chrome through QWindowKit: the editor's TitleBar replaces the system title bar (Snap Layouts on the
// Maximize button, system menu on the icon, drag and double-click on the free space), and Mica is asked for once.
// One owner for the backdrop: QWindowKit; the style is not told to set one too.
#include "platform.h"

#include "titlebar.h"

#include <QAccessibilityHints>
#include <QEvent>
#include <QGuiApplication>
#include <QLabel>
#include <QMainWindow>
#include <QMenuBar>
#include <QPalette>
#include <QStyleHints>

#include <QWKWidgets/widgetwindowagent.h>

namespace kbl::ui {

namespace {

// Keeps the frame's dark-mode flag (and with it the Mica tint) on the palette the editor shows.
class DarkModeFollower : public QObject
{
public:
    DarkModeFollower(QWidget *window, QWK::WidgetWindowAgent *agent) : QObject(window), m_window(window), m_agent(agent)
    {
        sync();
        window->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_window
            && (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange
                || event->type() == QEvent::ThemeChange))
            sync();
        return false;
    }

private:
    void sync()
    {
        // The application palette: under Mica the window's own Window brush is transparent.
        const bool dark = QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
        if (int(dark) != m_dark) {
            m_dark = int(dark);
            m_agent->setWindowAttribute(QStringLiteral("dark-mode"), dark);
        }
    }

    QWidget *m_window;
    QWK::WidgetWindowAgent *m_agent;
    int m_dark = -1; // unknown until the first sync
};

} // namespace

const char kMicaStyleSheet[] = "QMainWindow { background: transparent; }\n"
                               "QHeaderView::section { padding-top: 0px; padding-bottom: 0px; }";

bool installWindowChrome(QMainWindow *window, QMenuBar *menus)
{
    window->setAttribute(Qt::WA_DontCreateNativeAncestors);
    auto *agent = new QWK::WidgetWindowAgent(window);
    agent->setup(window);

    auto *bar = new TitleBar(window, menus);
    agent->setTitleBar(bar);
    agent->setHitTestVisible(menus, true);
    agent->setSystemButton(QWK::WindowAgentBase::WindowIcon, bar->iconLabel());
    agent->setSystemButton(QWK::WindowAgentBase::Minimize, bar->minimizeButton());
    agent->setSystemButton(QWK::WindowAgentBase::Maximize, bar->maximizeButton());
    agent->setSystemButton(QWK::WindowAgentBase::Close, bar->closeButton());
    window->setMenuWidget(bar);

    // Mica shows through where the window paints no background of its own. Not under high contrast: the window
    // then paints the system's contrast colours (Fusion), and Windows draws no backdrop materials anyway.
    // The style sheet clears only the window's own background (a transparent Window brush in the window's palette
    // would reach every child: keys and selected tabs painted with it turn black). It puts every widget under
    // QStyleSheetStyle, whose header layout cuts the WinUI3Style labels at the bottom unless the sections get their
    // vertical padding from a rule (the sections are then a little taller than the style's own, the text whole).
    const auto syncMica = [window, agent] {
        const bool want = !highContrast();
        const bool mica = agent->setWindowAttribute(QStringLiteral("mica"), want) && want;
        window->setProperty("yakbdMica", mica);
        window->setStyleSheet(mica ? QString::fromLatin1(kMicaStyleSheet) : QString());
    };
    syncMica();
    QObject::connect(QGuiApplication::styleHints()->accessibility(), &QAccessibilityHints::contrastPreferenceChanged,
                     window, syncMica);
    new DarkModeFollower(window, agent);
    return true;
}

} // namespace kbl::ui
