// The QMK and Kanata page's "Fill from files" section: the board (targets.qmk layout, keys and USB ids, from a QMK
// info.json or keyboard.json) and the host table (targets.hostLayout, from the host's layout file). The editor reads
// neither file: Cli::fill runs `yakbd pin` with -board or -host and takes only the filled members back, as one undo
// step (a file older than 0.8 becomes 0.8 in the same step).
#pragma once

#include <QGroupBox>

#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;

namespace kbl {

class AppSettings;
class Asker;
class Cli;
class KblDocument;

class BoardSection : public QGroupBox
{
    Q_OBJECT

public:
    static constexpr const char *pointer = "/targets/qmk/keys";

    BoardSection(KblDocument *doc, Cli *cli, AppSettings *settings, std::function<Asker &()> asker, QWidget *parent = nullptr);

    // What the section shows for the board and the host table ("LAYOUT_60_ansi, 61 keys", "not set").
    QString boardText() const;
    QString hostText() const;

private:
    void pick(const QString &what);
    void sync();

    KblDocument *m_doc;
    Cli *m_cli;
    AppSettings *m_settings;
    std::function<Asker &()> m_asker;
    QLabel *m_board;
    QLabel *m_host;
    QPushButton *m_fillBoard;
    QLineEdit *m_layoutMacro; // -board-layout: shows targets.qmk.layout until typed into
    QLineEdit *m_keyboard;    // -keyboard: shows targets.qmk.keyboard until typed into
    QPushButton *m_fillHost;
};

} // namespace kbl
