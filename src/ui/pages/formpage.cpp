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
         "/targets/windows", {}},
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
        {"targets", QT_TR_NOOP("Other Targets"), QT_TR_NOOP("Choices for writing MSKLC .klc files and CLDR keyboards."),
         "/targets", {QStringLiteral("klc"), QStringLiteral("cldr")}},
    };
    for (const Spec &s : specs)
        if (key == QLatin1String(s.key))
            return new FormPage(doc, schema, tr(s.heading), tr(s.note), QLatin1String(s.base), s.sections);
    return nullptr;
}

FormPage::FormPage(KblDocument *doc, SchemaModel *schema, const QString &heading, const QString &note,
                   const QString &basePointer, const QStringList &sections, QWidget *parent)
    : Page(parent), m_doc(doc), m_schema(schema), m_base(basePointer), m_sections(sections)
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
    // A part of the file that a later format version added (targets.macos in a 0.1 file): its first value raises
    // the file's version (the editor writes the lowest version that holds the file, SPEC §1.1).
    m_versionNote = new QLabel(content);
    m_versionNote->setObjectName(QStringLiteral("versionNote"));
    m_versionNote->setWordWrap(true);
    m_versionNote->setMaximumWidth(720);
    v->addWidget(m_versionNote);

    if (sections.isEmpty()) {
        m_forms << new SchemaForm(doc, schema, basePointer, {}, 0, content);
        v->addWidget(m_forms.last());
    } else {
        for (const QString &s : sections) {
            auto *h = new QLabel(s, content);
            h->setFont(ui::font(ui::Subtitle));
            v->addSpacing(pad);
            v->addWidget(h);
            m_forms << new SchemaForm(doc, schema, basePointer + QLatin1Char('/') + s, {}, 0, content);
            v->addWidget(m_forms.last());
        }
    }
    v->addStretch(1);
    m_scroll->setWidget(content);

    connect(doc, &KblDocument::changed, this, &FormPage::syncVersionNote);
    connect(schema, &SchemaModel::versionChanged, this, &FormPage::syncVersionNote);
    syncVersionNote();
}

void FormPage::syncVersionNote()
{
    const QString fileVersion = m_doc->loaded() ? m_doc->formatVersion() : QString();
    const QString pageVersion =
        m_schema->versionFor(m_sections.isEmpty() ? m_base : m_base + QLatin1Char('/') + m_sections.first());
    const bool newer = !fileVersion.isEmpty() && !pageVersion.isEmpty() && pageVersion > fileVersion;
    m_versionNote->setText(newer ? tr("New in format version %1. This file is version %2: the first value you set "
                                      "here makes it a %1 file.")
                                       .arg(pageVersion, fileVersion)
                                 : QString());
    m_versionNote->setVisible(newer);
}

void FormPage::select(const QString &pointer)
{
    m_selected = pointer;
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
