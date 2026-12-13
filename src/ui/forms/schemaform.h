// A form generated from the kbl JSON Schema for the object at a document pointer. The rows are rebuilt only when
// the field list really changes, so an edit keeps the fields (and the focus) in place. An empty field is absent from
// the file, so the format's default (or the CLI's default rule) applies. Each commit (Enter, focus loss, a choice)
// is one undo step.
#pragma once

#include <QVariant>
#include <QWidget>

#include <functional>
#include <vector>

class QFormLayout;
class QLabel;

namespace kbl {

class KblDocument;
class SchemaModel;

class SchemaForm : public QWidget
{
    Q_OBJECT

public:
    // schemaPointer empty: the schema of docPointer (follows the file's version). depth: nesting of object fields
    // (objects below depth 2 get a nested form, deeper ones a link to the JSON page). omit: members the page shows
    // in a section of its own (the Windows page's taskbar icon).
    SchemaForm(KblDocument *doc, SchemaModel *schema, const QString &docPointer, const QString &schemaPointer = {},
               int depth = 0, QWidget *parent = nullptr, const QStringList &omit = {});

    QString docPointer() const { return m_docPointer; }
    // Focuses the editor of the field that holds pointer (itself or a member below it); false when no field does.
    // The editor is returned through `editor` so the page can scroll to it.
    bool reveal(const QString &pointer, QWidget **editor = nullptr);
    // The editor widget of the field at a document pointer (also in nested forms), or null.
    QWidget *editorFor(const QString &pointer) const;
    // Whether the schema of the file's version has fields here (a 0.8 member in an older file has none).
    bool hasFields() const { return !m_fields.isEmpty(); }

signals:
    void fieldsChanged();

private:
    struct Row {
        QVariantMap field;
        QString pointer;
        QLabel *label = nullptr;
        QWidget *editor = nullptr;     // the focusable widget (null for nested objects)
        SchemaForm *nested = nullptr;  // object fields
        std::function<void()> sync;    // shows the document's value
    };

    void refresh();
    void rebuild(const QVariantList &fields);
    void addRow(const QVariantMap &field);
    void commitText(const Row &row, const QString &text, bool numeric);

    KblDocument *m_doc;
    SchemaModel *m_schema;
    QString m_docPointer;
    QString m_fixedSchema;
    int m_depth;
    QStringList m_omit;
    QVariantList m_fields;
    std::vector<Row> m_rows;
    QFormLayout *m_form;
};

} // namespace kbl
