// Preferences (macOS: Settings): appearance, the yakbd program and automatic update checks. A window of its own, not modal; every change
// applies at once (no OK), as desktop preference windows do.
#pragma once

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

private:
    void syncAppearance();
    void syncCli();

    AppSettings *m_settings;
    Cli *m_cli;
    std::function<Asker &()> m_asker;
    QButtonGroup *m_appearance;
    QLineEdit *m_cliPath;
    QPushButton *m_automatic;
    QLabel *m_cliState;
};

} // namespace kbl
