#include "schemaform.h"

#include "kbldocument.h"
#include "schemamodel.h"
#include "ui/icons.h"
#include "ui/ui.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QAction>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QStyle>
#include <QVBoxLayout>

namespace kbl {

namespace {

QStringList stringsAt(KblDocument *doc, const QString &pointer)
{
    QStringList out;
    if (!doc->exists(pointer))
        return out;
    const QJsonArray a = QJsonDocument::fromJson(doc->jsonAt(pointer).toUtf8()).array();
    for (const auto &v : a)
        out << v.toString();
    return out;
}

// A field's editor and its description under it.
QWidget *withDescription(QWidget *editor, const QString &description, QWidget *parent)
{
    if (description.isEmpty())
        return editor;
    auto *box = new QWidget(parent);
    auto *v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(2);
    v->addWidget(editor);
    auto *help = new QLabel(description, box);
    help->setWordWrap(true);
    help->setFont(ui::font(ui::Caption));
    help->setForegroundRole(QPalette::PlaceholderText);
    v->addWidget(help);
    return box;
}

} // namespace

SchemaForm::SchemaForm(KblDocument *doc, SchemaModel *schema, const QString &docPointer, const QString &schemaPointer,
                       int depth, QWidget *parent)
    : QWidget(parent), m_doc(doc), m_schema(schema), m_docPointer(docPointer), m_fixedSchema(schemaPointer),
      m_depth(depth), m_form(new QFormLayout(this))
{
    m_form->setContentsMargins(0, 0, 0, 0);
    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    // The label column is as wide as the widest label (QFormLayout); a clear gap keeps "localizedNames" off a value
    // that is plain text, which has no frame of its own.
    m_form->setHorizontalSpacing(qMax(16, 2 * style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing)));
    connect(doc, &KblDocument::changed, this, &SchemaForm::refresh);
    connect(doc, &KblDocument::loadedChanged, this, &SchemaForm::refresh);
    connect(schema, &SchemaModel::versionChanged, this, &SchemaForm::refresh);
    refresh();
}

void SchemaForm::refresh()
{
    const QString sp = m_fixedSchema.isEmpty() ? m_schema->schemaFor(m_docPointer) : m_fixedSchema;
    const QVariantList fields = sp.isEmpty() ? QVariantList() : m_schema->fields(sp);
    if (fields != m_fields)
        rebuild(fields);
    for (const Row &r : m_rows) {
        if (r.label) {
            QFont f = r.label->font();
            f.setBold(m_doc->exists(r.pointer));
            r.label->setFont(f);
        }
        if (r.sync)
            r.sync();
    }
}

void SchemaForm::rebuild(const QVariantList &fields)
{
    // Taken out and deleted later: a commit in one of these editors may be what changed the field list.
    while (m_form->rowCount() > 0) {
        const QFormLayout::TakeRowResult taken = m_form->takeRow(0);
        for (QLayoutItem *item : {taken.labelItem, taken.fieldItem}) {
            if (item && item->widget()) {
                item->widget()->hide();
                item->widget()->deleteLater();
            }
            delete item;
        }
    }
    m_rows.clear();
    m_fields = fields;
    for (const QVariant &f : fields)
        addRow(f.toMap());
}

void SchemaForm::commitText(const Row &row, const QString &text, bool numeric)
{
    const QString name = row.field.value(QStringLiteral("name")).toString();
    if (text.isEmpty()) {
        if (m_doc->exists(row.pointer))
            m_doc->removeAt(row.pointer, tr("Clear %1").arg(name));
        return;
    }
    const QVariant v = numeric ? QVariant(text.toDouble()) : QVariant(text);
    if (m_doc->exists(row.pointer)) {
        const QVariant cur = m_doc->valueAt(row.pointer);
        if (numeric ? (cur.canConvert<double>() && m_doc->typeAt(row.pointer) == QLatin1String("number")
                       && cur.toDouble() == v.toDouble())
                    : (cur.typeId() == QMetaType::QString && cur.toString() == text))
            return;
    }
    m_doc->setValueAt(row.pointer, v, tr("Set %1").arg(name));
}

void SchemaForm::addRow(const QVariantMap &field)
{
    Row row;
    row.field = field;
    const QString name = field.value(QStringLiteral("name")).toString();
    const QString kind = field.value(QStringLiteral("kind"), QStringLiteral("json")).toString();
    const QString description = field.value(QStringLiteral("description")).toString();
    row.pointer = m_docPointer + QLatin1Char('/') + name; // schema member names need no escaping in pointers
    const QString ptr = row.pointer;
    KblDocument *doc = m_doc;

    if (kind == QLatin1String("object") && m_depth < 2) {
        auto *group = new QGroupBox(name, this);
        auto *v = new QVBoxLayout(group);
        if (!description.isEmpty()) {
            auto *help = new QLabel(description, group);
            help->setWordWrap(true);
            help->setForegroundRole(QPalette::PlaceholderText);
            v->addWidget(help);
        }
        row.nested = new SchemaForm(m_doc, m_schema, ptr, field.value(QStringLiteral("schema")).toString(),
                                    m_depth + 1, group);
        v->addWidget(row.nested);
        group->setToolTip(description);
        m_form->addRow(group);
        m_rows.push_back(std::move(row));
        return;
    }

    const bool required = field.value(QStringLiteral("required")).toBool();
    row.label = new QLabel(name + (required ? QStringLiteral(" *") : QString()), this);
    row.label->setToolTip(description);
    QWidget *shown = nullptr;
    auto findRow = [this, ptr]() -> const Row * {
        for (const Row &r : m_rows)
            if (r.pointer == ptr)
                return &r;
        return nullptr;
    };

    if (kind == QLatin1String("string") || kind == QLatin1String("integer") || kind == QLatin1String("number")
        || kind == QLatin1String("stringList")) {
        auto *edit = new QLineEdit(this);
        const bool numeric = kind == QLatin1String("integer") || kind == QLatin1String("number");
        const bool list = kind == QLatin1String("stringList");
        QString pattern;
        if (kind == QLatin1String("integer"))
            pattern = QStringLiteral("-?\\d+");
        else if (kind == QLatin1String("number"))
            pattern = QStringLiteral("-?\\d+(\\.\\d+)?([eE][+-]?\\d+)?");
        else if (!list)
            pattern = field.value(QStringLiteral("pattern")).toString();
        if (!pattern.isEmpty()) {
            // Empty is always accepted: it removes the member.
            edit->setValidator(new QRegularExpressionValidator(
                QRegularExpression(QStringLiteral("^$|(?:%1)").arg(pattern)), edit));
            if (!numeric)
                edit->setToolTip(tr("Expected the pattern %1").arg(pattern));
            // A half-typed value that cannot be saved yet says so (Qt only commits acceptable input).
            const QString warning = numeric ? tr("Not saved: not a number yet")
                                            : tr("Not saved: does not match the pattern %1 yet").arg(pattern);
            auto *warn = edit->addAction(ui::icon(QStringLiteral("warning_16_regular")), QLineEdit::TrailingPosition);
            warn->setObjectName(ptr + QStringLiteral("#invalid"));
            warn->setToolTip(warning);
            warn->setVisible(false);
            connect(edit, &QLineEdit::textChanged, edit, [edit, warn, warning, description] {
                const bool bad = !edit->hasAcceptableInput();
                if (bad == warn->isVisible())
                    return;
                warn->setVisible(bad);
                edit->setProperty("invalid", bad);
                edit->setAccessibleDescription(bad ? warning + QStringLiteral(". ") + description : description);
            });
        }
        // Not being edited, a long value shows its start (QLineEdit keeps the end in view after setText or typing).
        connect(edit, &QLineEdit::editingFinished, edit, [edit] {
            if (!edit->hasFocus())
                edit->setCursorPosition(0);
        });
        QString placeholder = tr("not set");
        if (list)
            placeholder = tr("not set; comma-separated");
        else if (numeric && field.contains(QStringLiteral("minimum")) && field.contains(QStringLiteral("maximum")))
            placeholder = tr("not set (%1–%2)")
                              .arg(field.value(QStringLiteral("minimum")).toDouble())
                              .arg(field.value(QStringLiteral("maximum")).toDouble());
        edit->setPlaceholderText(placeholder);
        connect(edit, &QLineEdit::editingFinished, this, [this, edit, list, numeric, findRow, ptr, name, doc] {
            const Row *r = findRow();
            if (!r)
                return;
            edit->setModified(false); // committed: the field follows the document again (undo, redo)
            if (!list) {
                commitText(*r, edit->text(), numeric);
                return;
            }
            QStringList items;
            for (const QString &s : edit->text().split(QLatin1Char(',')))
                if (!s.trimmed().isEmpty())
                    items << s.trimmed();
            if (items.isEmpty()) {
                if (doc->exists(ptr))
                    doc->removeAt(ptr, tr("Clear %1").arg(name));
            } else if (!doc->exists(ptr) || items != stringsAt(doc, ptr)) {
                doc->setValueAt(ptr, items, tr("Set %1").arg(name));
            }
        });
        row.sync = [edit, doc, ptr, kind, list] {
            if (edit->hasFocus() && edit->isModified())
                return; // the person is typing
            QString text;
            if (list) {
                text = stringsAt(doc, ptr).join(QStringLiteral(", "));
            } else if (doc->exists(ptr)) {
                const QString type = doc->typeAt(ptr);
                if (kind == QLatin1String("string") && type == QLatin1String("string"))
                    text = doc->valueAt(ptr).toString();
                else if (kind != QLatin1String("string") && type == QLatin1String("number"))
                    text = QString::number(doc->valueAt(ptr).toDouble(), 'g', 17);
            }
            if (edit->text() != text) {
                edit->setText(text);
                if (!edit->hasFocus())
                    edit->setCursorPosition(0);
            }
        };
        row.editor = edit;
        shown = edit;
    } else if (kind == QLatin1String("boolean") || kind == QLatin1String("enum")) {
        auto *combo = new QComboBox(this);
        const QStringList options = kind == QLatin1String("boolean")
            ? QStringList{tr("Yes (true)"), tr("No (false)")}
            : field.value(QStringLiteral("options")).toStringList();
        combo->addItem(tr("Not set (default)"));
        combo->addItems(options);
        const bool boolean = kind == QLatin1String("boolean");
        connect(combo, &QComboBox::activated, this, [doc, ptr, name, boolean, options](int i) {
            if (i == 0) {
                if (doc->exists(ptr))
                    doc->removeAt(ptr, tr("Clear %1").arg(name));
                return;
            }
            const QVariant v = boolean ? QVariant(i == 1) : QVariant(options.value(i - 1));
            if (doc->exists(ptr) && doc->valueAt(ptr) == v)
                return;
            doc->setValueAt(ptr, v, tr("Set %1").arg(name));
        });
        row.sync = [combo, doc, ptr, boolean, options] {
            int i = 0;
            if (doc->exists(ptr)) {
                const QVariant v = doc->valueAt(ptr);
                i = boolean ? (v.toBool() ? 1 : 2) : int(options.indexOf(v.toString())) + 1;
            }
            combo->setCurrentIndex(qMax(0, i));
        };
        row.editor = combo;
        shown = combo;
    } else if (kind == QLatin1String("enumSet")) {
        auto *box = new QWidget(this);
        auto *grid = new QGridLayout(box);
        grid->setContentsMargins(0, 0, 0, 0);
        const QStringList options = field.value(QStringLiteral("options")).toStringList();
        auto checks = std::make_shared<std::vector<QCheckBox *>>();
        for (int i = 0; i < options.size(); ++i) {
            auto *c = new QCheckBox(options[i], box);
            c->setObjectName(ptr + QLatin1Char('/') + options[i]);
            grid->addWidget(c, i / 3, i % 3);
            checks->push_back(c);
            connect(c, &QCheckBox::clicked, this, [doc, ptr, name, options, checks] {
                QStringList chosen;
                for (size_t k = 0; k < checks->size(); ++k)
                    if ((*checks)[k]->isChecked())
                        chosen << options[int(k)];
                doc->setValueAt(ptr, chosen, tr("Set %1").arg(name));
            });
        }
        const int last = int((options.size() + 2) / 3);
        auto *reset = new QPushButton(tr("Use default"), box);
        reset->setAccessibleName(tr("Use default for %1").arg(name));
        auto *unset = new QLabel(tr("not set: the default applies"), box);
        unset->setForegroundRole(QPalette::PlaceholderText);
        grid->addWidget(reset, last, 0);
        grid->addWidget(unset, last, 0, 1, 3);
        connect(reset, &QPushButton::clicked, this,
                [doc, ptr, name] { doc->removeAt(ptr, tr("Clear %1").arg(name)); });
        row.sync = [doc, ptr, options, checks, reset, unset] {
            const bool present = doc->exists(ptr);
            const QStringList chosen = stringsAt(doc, ptr);
            for (size_t k = 0; k < checks->size(); ++k)
                (*checks)[k]->setChecked(chosen.contains(options[int(k)]));
            reset->setVisible(present);
            unset->setVisible(!present);
        };
        row.editor = checks->empty() ? static_cast<QWidget *>(reset) : checks->front();
        shown = box;
    } else {
        // Deeper objects, arrays of objects and anything else: a preview and a link to the JSON page.
        auto *box = new QWidget(this);
        auto *h = new QHBoxLayout(box);
        h->setContentsMargins(0, 0, 0, 0);
        auto *preview = new QLabel(box);
        preview->setTextFormat(Qt::PlainText);
        preview->setMinimumWidth(40);
        preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto *button = new QPushButton(box);
        button->setAccessibleName(name);
        h->addWidget(preview, 1);
        h->addWidget(button);
        connect(button, &QPushButton::clicked, this, [doc, ptr] { doc->navigate(QStringLiteral("/json-view") + ptr); });
        row.sync = [doc, ptr, preview, button] {
            const bool present = doc->exists(ptr);
            QString text = present ? doc->jsonAt(ptr).simplified() : tr("not set");
            if (text.size() > 120)
                text = text.left(119) + QChar(0x2026);
            preview->setText(text);
            preview->setFont(present ? QFontDatabase::systemFont(QFontDatabase::FixedFont) : QFont());
            preview->setForegroundRole(present ? QPalette::WindowText : QPalette::PlaceholderText);
            button->setText(present ? tr("Edit as JSON") : tr("Add as JSON"));
        };
        row.editor = button;
        shown = box;
    }

    row.editor->setObjectName(row.editor->objectName().isEmpty() ? ptr : row.editor->objectName());
    if (row.editor->accessibleName().isEmpty())
        row.editor->setAccessibleName(name);
    row.editor->setAccessibleDescription(description);
    if (row.editor->toolTip().isEmpty())
        row.editor->setToolTip(description);
    row.label->setBuddy(row.editor);
    m_form->addRow(row.label, withDescription(shown, description, this));
    m_rows.push_back(std::move(row));
}

QWidget *SchemaForm::editorFor(const QString &pointer) const
{
    for (const Row &r : m_rows) {
        if (r.nested) {
            if (QWidget *w = r.nested->editorFor(pointer))
                return w;
        } else if (r.pointer == pointer) {
            return r.editor;
        }
    }
    return nullptr;
}

bool SchemaForm::reveal(const QString &pointer, QWidget **editor)
{
    for (const Row &r : m_rows) {
        if (pointer != r.pointer && !pointer.startsWith(r.pointer + QLatin1Char('/')))
            continue;
        if (r.nested)
            return r.nested->reveal(pointer, editor);
        r.editor->setFocus(Qt::OtherFocusReason);
        if (auto *edit = qobject_cast<QLineEdit *>(r.editor))
            edit->selectAll();
        if (editor)
            *editor = r.editor;
        return true;
    }
    return false;
}

} // namespace kbl
