#include "formpage.h"

#include "cli.h"
#include "kbldocument.h"
#include "schemamodel.h"
#include "ui/forms/schemaform.h"
#include "ui/ui.h"

#include <QLabel>
#include <QPointer>
#include <QScrollArea>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace kbl {

FormPage *FormPage::create(const QString &key, KblDocument *doc, SchemaModel *schema)
{
    struct Spec {
        const char *key;
        const char *heading;
        const char *note;
        const char *base;
        QStringList omit; // members shown by a section of their own (addSection)
    };
    // The core's pages, then one page per output (SPEC §16), shown while the file adds it (MainWindow). An output
    // page's note says what the output writes; outputNote() adds what an empty field does.
    static const Spec specs[] = {
        {"metadata", QT_TR_NOOP("Metadata"),
         QT_TR_NOOP("Who made the layout and what it is called. Outputs that show a name take it from here unless "
                    "their own settings name one."),
         "/metadata", {}},
        {"settings", QT_TR_NOOP("Behaviour"),
         QT_TR_NOOP("How Caps Lock, Shift and normalisation behave (SPEC §5). An output that cannot express a "
                    "choice lists it under Losses in the Problems panel."),
         "/settings", {}},
        {"hostLayout", QT_TR_NOOP("Host Layout"),
         QT_TR_NOOP("The layout selected on the computer a programmable keyboard is plugged into: QMK, VIA, Vial "
                    "and Kanata send each character as the key press that types it under this layout."),
         "/hostLayout", {}},
        {"windows", QT_TR_NOOP("Windows"), QT_TR_NOOP("Settings of the Windows build: layout DLLs and an installer."),
         "/targets/windows", {QStringLiteral("indicatorIcon")}},
        {"klc", QT_TR_NOOP("MSKLC .klc"),
         QT_TR_NOOP("Settings of the MSKLC source file (File › Export). Every other .klc value comes from the "
                    "Windows settings when Windows is added."),
         "/targets/klc", {}},
        {"cldr", QT_TR_NOOP("CLDR Keyboard"), QT_TR_NOOP("Settings of the CLDR Keyboard 3.0 file (File › Export)."),
         "/targets/cldr", {}},
        {"macos", QT_TR_NOOP("macOS"), QT_TR_NOOP("Settings of the macOS build: a .keylayout file in a layout bundle."),
         "/targets/macos", {}},
        {"xkb", QT_TR_NOOP("Linux (XKB)"),
         QT_TR_NOOP("Settings of the Linux build: XKB symbols and Compose files for Wayland and X11."), "/targets/xkb", {}},
        {"android", QT_TR_NOOP("Android (physical)"),
         QT_TR_NOOP("Settings of the physical-keyboard build: a folder with a key character map, its resources and "
                    "the manifest receiver of an Android app."),
         "/targets/android", {}},
        {"androidime", QT_TR_NOOP("Android (on-screen)"),
         QT_TR_NOOP("Settings of the on-screen keyboard build: the sources of an Android input method. It builds the "
                    "touch layers (Touch Layout)."),
         "/targets/androidime", {}},
        {"ios", QT_TR_NOOP("iOS"),
         QT_TR_NOOP("Settings of the iOS build: the sources of one keyboard extension. It builds the touch layers "
                    "(Touch Layout)."),
         "/targets/ios", {}},
        {"chromeos", QT_TR_NOOP("ChromeOS"), QT_TR_NOOP("Settings of the ChromeOS input-method extension."),
         "/targets/chromeos", {}},
        {"keyman", QT_TR_NOOP("Keyman"), QT_TR_NOOP("Settings of the Keyman keyboard package."), "/targets/keyman", {}},
        {"qmk", QT_TR_NOOP("QMK"),
         QT_TR_NOOP("Settings of the keymap of a programmable keyboard that runs QMK (keymap.json): the board, its "
                    "matrix and the layers. VIA and Vial read them too. Characters come from the Host Layout."),
         "/targets/qmk", {}},
        {"via", QT_TR_NOOP("VIA"),
         QT_TR_NOOP("Settings of the VIA layout file (File › Export): the board's USB IDs and the file's name. The board "
                    "and layers come from QMK."),
         "/targets/via", {}},
        {"vial", QT_TR_NOOP("Vial"),
         QT_TR_NOOP("Settings of the Vial layout file (File › Export). The board and layers come from QMK."),
         "/targets/vial", {}},
        {"kanata", QT_TR_NOOP("Kanata"),
         QT_TR_NOOP("Settings of the Kanata configuration (.kbd). Characters come from the Host Layout."),
         "/targets/kanata", {}},
        {"dof", QT_TR_NOOP("dof"), QT_TR_NOOP("Settings of the .dof layout file (File › Export)."), "/targets/dof", {}},
        {"akl", QT_TR_NOOP("akl.gg"), QT_TR_NOOP("Settings of the akl.gg layout file (File › Export)."), "/targets/akl", {}},
        {"kbdgen", QT_TR_NOOP("kbdgen"),
         QT_TR_NOOP("Settings of the kbdgen bundle (File › Export): the bundle data of its Android and macOS builds."),
         "/targets/kbdgen", {}},
        {"keyd", QT_TR_NOOP("keyd"),
         QT_TR_NOOP("Settings of the keyd build: a configuration file (.conf) in the shape of keyd's own layouts and "
                    "the compose lines its characters need, and an installer archive. keyd sends characters outside "
                    "ASCII as compose sequences: they type in X11 and Wayland applications whose display server layout "
                    "is US and whose input method reads the compose lines, not on the text console."),
         "/targets/keyd", {}},
    };
    for (const Spec &s : specs)
        if (key == QLatin1String(s.key)) {
            QString note = tr(s.note);
            if (QLatin1String(s.base).startsWith(QLatin1String("/targets/")))
                note += QLatin1Char(' ') + outputNote(Cli::isBuildTarget(QLatin1String(s.key)));
            return new FormPage(doc, schema, tr(s.heading), note, QLatin1String(s.base), {}, s.omit);
        }
    return nullptr;
}

QString FormPage::outputNote(bool build)
{
    if (build)
        return tr("A field left empty takes the value of this output's default rule: the Defaults tab of the Problems "
                  "panel lists each value taken that way, and Layout › Pin … Defaults writes them into the file. What "
                  "the build cannot express is listed under Losses.");
    return tr("A field left empty takes the value of this output's default rule. What the file cannot express is "
              "listed under Losses after File › Export.");
}

void FormPage::addFooter(QWidget *widget)
{
    widget->setParent(m_scroll->widget());
    m_content->insertWidget(m_content->count() - 1, widget); // above the stretch
}

FormPage::FormPage(KblDocument *doc, SchemaModel *schema, const QString &heading, const QString &note,
                   const QString &basePointer, const QStringList &sections, const QStringList &omit, QWidget *parent)
    : Page(parent)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setFocusPolicy(Qt::NoFocus); // Tab goes to the fields; the area scrolls to the focused one
    outer->addWidget(m_scroll);

    auto *content = new QWidget(m_scroll);
    content->setMaximumWidth(900);
    auto *v = new QVBoxLayout(content);
    const int pad = style()->pixelMetric(QStyle::PM_LayoutLeftMargin);
    v->setContentsMargins(pad * 2, pad * 2, pad * 2, pad * 2);

    auto *title = new QLabel(heading, content);
    title->setObjectName(QStringLiteral("heading"));
    title->setFont(ui::font(ui::Title));
    v->addWidget(title);
    auto *noteLabel = new QLabel(note, content);
    noteLabel->setWordWrap(true);
    noteLabel->setMaximumWidth(720);
    v->addWidget(noteLabel);

    if (sections.isEmpty()) {
        m_forms << new SchemaForm(doc, schema, basePointer, {}, 0, content, omit);
        v->addWidget(m_forms.last());
    } else {
        for (const QString &s : sections) {
            auto *h = new QLabel(s, content);
            h->setFont(ui::font(ui::Subtitle));
            h->setContentsMargins(0, pad, 0, 0);
            v->addWidget(h);
            auto *form = new SchemaForm(doc, schema, basePointer + QLatin1Char('/') + s, {}, 0, content);
            m_forms << form;
            v->addWidget(form);
            // A section the file's format does not have (targets.qmk before 0.8) shows no heading.
            auto follow = [h, form] { h->setVisible(form->hasFields()); };
            connect(form, &SchemaForm::fieldsChanged, h, follow);
            follow();
        }
    }
    m_content = v;
    v->addStretch(1);
    m_scroll->setWidget(content);
}

void FormPage::addSection(QWidget *section, const QString &pointer, bool atTop)
{
    section->setParent(m_scroll->widget());
    m_content->insertWidget(atTop ? 2 : m_content->count() - 1, section); // under the heading and note, or above the stretch
    if (atTop) {
        // Tab follows the reading order: the section's fields before the generated ones (made earlier).
        QList<QWidget *> order;
        auto collect = [&order](QWidget *root) {
            for (QWidget *w = root->nextInFocusChain(); w != root; w = w->nextInFocusChain())
                if (root->isAncestorOf(w) && (w->focusPolicy() & Qt::TabFocus))
                    order << w;
        };
        collect(section);
        for (SchemaForm *form : std::as_const(m_forms))
            collect(form);
        for (qsizetype i = 1; i < order.size(); ++i)
            QWidget::setTabOrder(order[i - 1], order[i]);
    }
    m_sections.push_back({pointer, section});
}

void FormPage::select(const QString &pointer)
{
    m_selected = pointer;
    for (const auto &[at, section] : std::as_const(m_sections)) {
        if (pointer != at && !pointer.startsWith(at + QLatin1Char('/')))
            continue;
        QWidget *first = section;
        for (QWidget *w = section->nextInFocusChain(); w != section; w = w->nextInFocusChain())
            if (section->isAncestorOf(w) && w->isEnabled() && w->isVisibleTo(section) && (w->focusPolicy() & Qt::TabFocus)) {
                first = w;
                break;
            }
        first->setFocus(Qt::OtherFocusReason);
        QTimer::singleShot(0, this, [this, section = QPointer<QWidget>(section)] {
            if (section)
                m_scroll->ensureWidgetVisible(section, 40, 40);
        });
        return;
    }
    for (SchemaForm *f : std::as_const(m_forms)) {
        QWidget *editor = nullptr;
        if (f->reveal(pointer, &editor)) {
            // After the page is shown and laid out.
            QTimer::singleShot(0, this, [this, editor = QPointer<QWidget>(editor)] {
                if (editor)
                    m_scroll->ensureWidgetVisible(editor, 40, 40);
            });
            return;
        }
    }
}

} // namespace kbl
