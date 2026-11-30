// Preferences (macOS: Settings): appearance, the yakbd program and automatic update checks. A window of its own, not modal; every change
// applies at once (no OK), as desktop preference windows do. It opens over the main window and within that window's
// screen; content that does not fit (a small screen at a large display scale) scrolls.
#pragma once

#include <QMargins>
#include <QRect>
#include <QWidget>
#include <functional>

class QButtonGroup;
class QLabel;
class QLineEdit;
class QPushButton;

namespace kbl {

class AppSettings;
class Asker;
class Cli;

class SettingsWindow : public QWidget
{
    Q_OBJECT

public:
    SettingsWindow(AppSettings *settings, Cli *cli, std::function<Asker &()> asker, QWidget *parent = nullptr);

    // Sizes the window for its content and centres it over anchor (the main window), both within the available
    // geometry of anchor's screen. Call before show().
    void placeOver(const QWidget *anchor);
    // The window geometry (without frame) for a window that wants size, centred over anchor (a frame geometry) and
    // with its frame inside available: the size shrinks to fit, then the frame moves inside.
    static QRect fit(QSize wanted, const QRect &anchor, const QRect &available, const QMargins &frame);

private:
    void syncAppearance();
    void syncCli();

    AppSettings *m_settings;
    Cli *m_cli;
    std::function<Asker &()> m_asker;
    QWidget *m_content;
    QButtonGroup *m_appearance;
    QLineEdit *m_cliPath;
    QPushButton *m_automatic;
    QLabel *m_cliState;
};

} // namespace kbl
