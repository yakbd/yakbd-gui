#include "formpage.h"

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
        QStringList sections;
        QStringList omit; // members shown by a section of their own (addSection)
    };
    static const Spec specs[] = {
        {"metadata", QT_TR_NOOP("Metadata"),
         QT_TR_NOOP("Who made the layout and what it is called. The name is the default display name everywhere."),
         "/metadata", {}},
        {"settings", QT_TR_NOOP("Behaviour"),
         QT_TR_NOOP("How Caps Lock, Shift and normalisation behave on every target (SPEC §5)."), "/settings", {}},
        {"windows", QT_TR_NOOP("Windows Target"),
         QT_TR_NOOP("Choices for the Windows build. Empty fields use the default rules; with Windows as the target "
                    "(Layout › Target), Layout › Pin Windows Defaults writes the chosen values into the file. The "
                    "Defaults tab of the Problems panel lists every choice taken from a rule."),
         "/targets/windows", {}, {QStringLiteral("indicatorIcon")}},
        {"macos", QT_TR_NOOP("macOS Target"),
         QT_TR_NOOP("Choices for the macOS build: a .keylayout file in a layout bundle. Empty fields use the default "
                    "rules; with macOS as the target (Layout › Target), Layout › Pin macOS Defaults writes the chosen "
                    "values into the file."),
         "/targets/macos", {}},
        {"xkb", QT_TR_NOOP("Linux Target (XKB)"),
         QT_TR_NOOP("Choices for the Linux build: XKB symbols and Compose files for Wayland and X11. Empty fields use "
                    "the default rules; with Linux (XKB) as the target (Layout › Target), Layout › Pin Linux (XKB) "
                    "Defaults writes the chosen values into the file."),
         "/targets/xkb", {}},
        {"android", QT_TR_NOOP("Android Target"),
         QT_TR_NOOP("Choices for the two Android builds, each a folder of sources for your own Android app: a "
                    "physical-keyboard layout (a key character map) and an on-screen keyboard (an input method). "
                    "Empty fields use the default rules; Layout › Pin … Defaults writes the chosen values into the "
                    "file."),
         "/targets", {QStringLiteral("android"), QStringLiteral("androidime")}},
        {"ios", QT_TR_NOOP("iOS Target"),
         QT_TR_NOOP("Choices for the iOS build: the sources of one keyboard extension to add to your own app. Empty "
                    "fields use the default rules; with iOS as the target (Layout › Target), "
                    "Layout › Pin iOS Defaults writes the chosen values into the file."),
         "/targets/ios", {}},
        {"chromeosKeyman", QT_TR_NOOP("ChromeOS and Keyman Targets"),
         QT_TR_NOOP("Choices for the ChromeOS input-method extension and the Keyman keyboard package. Empty fields use "
                    "the default rules."),
         "/targets", {QStringLiteral("chromeos"), QStringLiteral("keyman")}},
        {"qmkKanata", QT_TR_NOOP("QMK and Kanata Targets"),
         QT_TR_NOOP("Choices for the keymap of a programmable keyboard that runs QMK (keymap.json, and the VIA and Vial "
                    "files of File › Export) and for a Kanata configuration (.kbd). The keyboard sends key presses: each "
                    "character is sent as the press that types it under the host layout, the layout selected on the "
                    "computer it is plugged into (hostLayout). Empty fields use the default rules; Layout › Pin … "
                    "Defaults writes the chosen values into the file. The fields are format 0.8's: a fill raises an older file to "
                    "0.8."),
         "/targets", {QStringLiteral("qmk"), QStringLiteral("kanata"), QStringLiteral("hostLayout")}},
        {"targets", QT_TR_NOOP("Other Targets"),
         QT_TR_NOOP("Choices for writing MSKLC .klc files, CLDR keyboards, and dof and akl.gg layout files (File › "
                    "Export)."),
         "/targets", {QStringLiteral("klc"), QStringLiteral("cldr"), QStringLiteral("dof"), QStringLiteral("akl")}},
    };
    for (const Spec &s : specs)
        if (key == QLatin1String(s.key))
            return new FormPage(doc, schema, tr(s.heading), tr(s.note), QLatin1String(s.base), s.sections, s.omit);
    return nullptr;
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
