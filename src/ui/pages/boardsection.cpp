#include "boardsection.h"

#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "ui/asker.h"
#include "ui/ui.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace kbl {

BoardSection::BoardSection(KblDocument *doc, Cli *cli, AppSettings *settings, std::function<Asker &()> asker, QWidget *parent)
    : QGroupBox(tr("Fill from files"), parent), m_doc(doc), m_cli(cli), m_settings(settings), m_asker(std::move(asker))
{
    setObjectName(QStringLiteral("boardSection"));
    auto *v = new QVBoxLayout(this);
    auto *note = new QLabel(tr("The board's keys come from its QMK info.json (or keyboard.json): those of the "
                               "layout macro named here (needed when the board has several), each key's position by "
                               "its row and place; the QMK keyboard name (its folder under keyboards/) is not in an "
                               "info.json and is taken from here. The host table comes from the layout file of the computer the keyboard is "
                               "plugged into (.klc, .dll, .keylayout, .kbl.json or an XKB symbols file). yakbd reads "
                               "both files; what it fills replaces what the file has, as one undo step."),
                            this);
    note->setObjectName(QStringLiteral("boardSectionNote"));
    note->setWordWrap(true);
    note->setForegroundRole(QPalette::PlaceholderText);
    v->addWidget(note);

    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    auto row = [this, form](const QString &label, QLabel *&text, QPushButton *&button, const QString &name, const QString &buttonText) {
        auto *box = new QWidget(this);
        auto *h = new QHBoxLayout(box);
        h->setContentsMargins(0, 0, 0, 0);
        text = new QLabel(box);
        text->setObjectName(name + QStringLiteral("Text"));
        text->setTextFormat(Qt::PlainText);
        text->setWordWrap(true);
        button = new QPushButton(buttonText, box);
        button->setObjectName(name + QStringLiteral("Fill"));
        h->addWidget(text, 1);
        h->addWidget(button);
        auto *l = new QLabel(label, this);
        l->setBuddy(button);
        form->addRow(l, box);
    };
    row(tr("Board"), m_board, m_fillBoard, QStringLiteral("board"), tr("Fill from info.json…"));
    m_fillBoard->setAccessibleName(tr("Fill board from info.json"));
    auto line = [this, form](const QString &label, const QString &name, const QString &placeholder) {
        auto *e = new QLineEdit(this);
        e->setObjectName(name);
        e->setAccessibleName(label);
        e->setPlaceholderText(placeholder);
        form->addRow(label, e);
        return e;
    };
    m_layoutMacro = line(tr("Layout macro"), QStringLiteral("boardLayoutMacro"), tr("the board's only one"));
    m_keyboard = line(tr("QMK keyboard name"), QStringLiteral("boardKeyboard"), tr("not set"));
    row(tr("Host layout"), m_host, m_fillHost, QStringLiteral("host"), tr("Fill from a layout file…"));
    m_fillHost->setAccessibleName(tr("Fill host table from a layout file"));
    v->addLayout(form);

    connect(m_fillBoard, &QPushButton::clicked, this, [this] { pick(QStringLiteral("board")); });
    connect(m_fillHost, &QPushButton::clicked, this, [this] { pick(QStringLiteral("host")); });
    connect(doc, &KblDocument::changed, this, &BoardSection::sync);
    // A filled board, or another document: the fields follow the file again.
    auto follow = [this] {
        m_layoutMacro->setModified(false);
        m_keyboard->setModified(false);
        sync();
    };
    connect(doc, &KblDocument::loadedChanged, this, follow);
    connect(doc, &KblDocument::filePathChanged, this, follow);
    connect(cli, &Cli::finished, this, [follow](const QString &op, bool ok) {
        if (op == QLatin1String("fill") && ok)
            follow();
    });
    connect(cli, &Cli::busyChanged, this, &BoardSection::sync);
    connect(cli, &Cli::programChanged, this, &BoardSection::sync);
    sync();
}

QString BoardSection::boardText() const
{
    const int keys = m_doc->countAt(QStringLiteral("/targets/qmk/keys"));
    const QString layout = m_doc->valueAt(QStringLiteral("/targets/qmk/layout")).toString();
    if (keys <= 0)
        return tr("not set");
    return layout.isEmpty() ? tr("%n key(s)", nullptr, keys) : tr("%1, %n key(s)", nullptr, keys).arg(layout);
}

QString BoardSection::hostText() const
{
    const int chars = m_doc->countAt(QStringLiteral("/targets/hostLayout/characters"));
    const QString name = m_doc->valueAt(QStringLiteral("/targets/hostLayout/name")).toString();
    if (chars <= 0)
        return tr("not set");
    return name.isEmpty() ? tr("%n character(s)", nullptr, chars) : tr("%1, %n character(s)", nullptr, chars).arg(name);
}

void BoardSection::sync()
{
    m_board->setText(boardText());
    m_host->setText(hostText());
    // The fields show the file's values unless typed into; what they hold goes to the next board fill.
    for (const auto &[edit, pointer] : {std::pair{m_layoutMacro, "/targets/qmk/layout"}, std::pair{m_keyboard, "/targets/qmk/keyboard"}})
        if (!edit->isModified())
            edit->setText(m_doc->valueAt(QLatin1String(pointer)).toString());
    // The fill runs yakbd pin with -board or -host: a yakbd that has the qmk target (format 0.8).
    const bool can = m_doc->loaded() && m_cli->available() && !m_cli->busy() && m_cli->hasTarget(QStringLiteral("qmk"));
    const QString why = !m_cli->available() || m_cli->hasTarget(QStringLiteral("qmk"))
                            ? QString()
                            : tr("The yakbd tool next to the editor has no QMK target (yakbd 0.11.0 or later has it)");
    for (QPushButton *b : {m_fillBoard, m_fillHost}) {
        b->setEnabled(can);
        b->setToolTip(why);
    }
}

void BoardSection::pick(const QString &what)
{
    const bool board = what == QLatin1String("board");
    const QStringList filters = board ? QStringList{tr("QMK board files (info.json keyboard.json *.json)"), tr("All files (*)")}
                                      : QStringList{tr("Keyboard layouts (*.klc *.dll *.keylayout *.kbl.json)"),
                                                    tr("All files, XKB symbols files (*)")};
    m_asker().openFile(this, board ? tr("Board of the Keyboard (QMK info.json)") : tr("Layout of the Host"),
                       m_settings->startFolder(QStringLiteral("open")), filters, [this, what](const QString &path) {
                           if (path.isEmpty())
                               return;
                           m_settings->setLastFolder(m_settings->folderOf(path));
                           const bool board = what == QLatin1String("board");
                           m_cli->fill(what, path, board ? m_layoutMacro->text().trimmed() : QString(),
                                       board ? m_keyboard->text().trimmed() : QString());
                       });
}

} // namespace kbl
