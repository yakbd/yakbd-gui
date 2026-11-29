#include "jsonpage.h"

#include "kbldocument.h"
#include "schemamodel.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace kbl {

JsonPage::JsonPage(KblDocument *doc, SchemaModel *schema, QWidget *parent) : Page(parent), m_doc(doc), m_schema(schema)
{
    const QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    auto *v = new QVBoxLayout(this);

    auto *top = new QHBoxLayout;
    auto *label = new QLabel(tr("JSON &Pointer"), this);
    m_pointerField = new QLineEdit(this);
    m_pointerField->setObjectName(QStringLiteral("jsonPointer"));
    m_pointerField->setFont(fixed);
    m_pointerField->setPlaceholderText(tr("/ is the whole file, e.g. /hardware/layers/0"));
    m_pointerField->setAccessibleName(tr("JSON Pointer"));
    label->setBuddy(m_pointerField);
    auto *showButton = new QPushButton(tr("Show"), this);
    top->addWidget(label);
    top->addWidget(m_pointerField, 1);
    top->addWidget(showButton);
    v->addLayout(top);

    m_missing = new QLabel(tr("Nothing is at this pointer yet; Apply creates it."), this);
    m_missing->setObjectName(QStringLiteral("jsonMissing"));
    v->addWidget(m_missing);
    m_describe = new QLabel(this);
    m_describe->setWordWrap(true);
    m_describe->setForegroundRole(QPalette::PlaceholderText);
    v->addWidget(m_describe);

    m_editor = new QPlainTextEdit(this);
    m_editor->setObjectName(QStringLiteral("jsonText"));
    m_editor->setFont(fixed);
    m_editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_editor->setTabChangesFocus(true);
    m_editor->setAccessibleName(tr("JSON text"));
    m_editor->setPlaceholderText(tr("Enter a pointer above, or follow a link from another page or the Problems panel"));
    v->addWidget(m_editor, 1);

    auto *bottom = new QHBoxLayout;
    m_error = new QLabel(this);
    m_error->setObjectName(QStringLiteral("jsonError"));
    m_error->setWordWrap(true);
    m_error->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_revert = new QPushButton(tr("Revert"), this);
    m_revert->setObjectName(QStringLiteral("jsonRevert"));
    m_remove = new QPushButton(tr("Remove"), this);
    m_remove->setObjectName(QStringLiteral("jsonRemove"));
    m_apply = new QPushButton(tr("Apply"), this);
    m_apply->setObjectName(QStringLiteral("jsonApply"));
    m_apply->setDefault(true);
    bottom->addWidget(m_error, 1);
    bottom->addWidget(m_revert);
    bottom->addWidget(m_remove);
    bottom->addWidget(m_apply);
    v->addLayout(bottom);

    connect(m_pointerField, &QLineEdit::returnPressed, this, [this] { showPointer(m_pointerField->text()); });
    connect(showButton, &QPushButton::clicked, this, [this] { showPointer(m_pointerField->text()); });
    connect(m_editor, &QPlainTextEdit::textChanged, this, &JsonPage::syncButtons);
    connect(m_revert, &QPushButton::clicked, this, [this] {
        m_editor->setPlainText(current());
        m_error->clear();
    });
    connect(m_remove, &QPushButton::clicked, this, [this] { m_doc->removeAt(m_pointer); });
    connect(m_apply, &QPushButton::clicked, this, [this] {
        m_error->setText(m_doc->setJsonAt(m_pointer, m_editor->toPlainText(), tr("Edit %1 as JSON").arg(m_pointer)));
    });
    connect(doc, &KblDocument::changed, this, &JsonPage::sync);
    connect(doc, &KblDocument::loadedChanged, this, &JsonPage::sync);
    showPointer(QString());
}

QString JsonPage::current() const
{
    return m_doc->jsonAt(m_pointer);
}

void JsonPage::select(const QString &pointer)
{
    const QString prefix = QStringLiteral("/json-view");
    showPointer(pointer.startsWith(prefix) ? pointer.mid(prefix.size()) : pointer);
    m_editor->setFocus(Qt::OtherFocusReason);
}

void JsonPage::showPointer(const QString &pointer)
{
    m_pointer = pointer;
    m_pointerField->setText(pointer);
    m_editor->setPlainText(current());
    m_error->clear();
    sync();
}

// The document changed: show its text unless the person is editing it.
void JsonPage::sync()
{
    if (!m_editor->hasFocus() || m_editor->toPlainText() == current())
        m_editor->setPlainText(current());
    m_missing->setVisible(!m_pointer.isEmpty() && !m_doc->exists(m_pointer));
    m_describe->setText(m_pointer.isEmpty() ? QString() : m_schema->describe(m_pointer));
    m_describe->setVisible(!m_describe->text().isEmpty());
    syncButtons();
}

void JsonPage::syncButtons()
{
    const bool edited = m_editor->toPlainText() != current();
    m_editor->setReadOnly(m_pointer.isEmpty());
    m_revert->setEnabled(edited);
    m_remove->setEnabled(!m_pointer.isEmpty() && m_doc->exists(m_pointer));
    m_apply->setEnabled(!m_pointer.isEmpty() && edited);
}

} // namespace kbl
