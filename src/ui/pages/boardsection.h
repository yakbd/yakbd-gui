// The "Fill from a file" sections: on the QMK page the board (targets.qmk layout and keys, and targets.via's USB ids
// when the file adds VIA, from a QMK info.json or keyboard.json), on the Host Layout page the host table (hostLayout,
// from the host's layout file). The editor reads neither file: Cli::fill runs `yakbd pin` with -board or -host and
// takes only the filled members back, as one undo step.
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
    static constexpr const char *hostPointer = "/hostLayout/characters";

    // what: "board" (the QMK page) or "host" (the Host Layout page).
    BoardSection(const QString &what, KblDocument *doc, Cli *cli, AppSettings *settings, std::function<Asker &()> asker,
                 QWidget *parent = nullptr);

    // What the section shows for the board and the host table ("LAYOUT_60_ansi, 61 keys", "not set").
    QString boardText() const;
    QString hostText() const;

private:
    void pick(const QString &what);
    void sync();

    QString m_what;
    KblDocument *m_doc;
    Cli *m_cli;
    AppSettings *m_settings;
    std::function<Asker &()> m_asker;
    QLabel *m_board = nullptr;
    QLabel *m_host = nullptr;
    QPushButton *m_fillBoard = nullptr;
    QLineEdit *m_layoutMacro = nullptr; // -board-layout: shows targets.qmk.layout until typed into
    QLineEdit *m_keyboard = nullptr;    // -keyboard: shows targets.qmk.keyboard until typed into
    QPushButton *m_fillHost = nullptr;
};

} // namespace kbl
