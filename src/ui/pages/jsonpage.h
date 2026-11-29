// Any part of the file as JSON, for what the other pages do not cover. Apply replaces that part as one undo step.
#pragma once

#include "ui/page.h"

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace kbl {

class KblDocument;
class SchemaModel;

class JsonPage : public Page
{
    Q_OBJECT

public:
    JsonPage(KblDocument *doc, SchemaModel *schema, QWidget *parent = nullptr);
    // A pointer of the file, or "/json-view" + one (the forms' "Edit as JSON" links).
    void select(const QString &pointer) override;
    QString pointer() const { return m_pointer; }

private:
    void showPointer(const QString &pointer);
    void sync();
    void syncButtons();
    QString current() const;

    KblDocument *m_doc;
    SchemaModel *m_schema;
    QString m_pointer;
    QLineEdit *m_pointerField;
    QLabel *m_missing;
    QLabel *m_describe;
    QPlainTextEdit *m_editor;
    QLabel *m_error;
    QPushButton *m_revert, *m_remove, *m_apply;
};

} // namespace kbl
