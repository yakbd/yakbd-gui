// A page of fields generated from the schema: Metadata, Behaviour and the target pages. One object of the file
// (basePointer), or several as sections (basePointer/section each).
#pragma once

#include "ui/page.h"

#include <QStringList>

class QLabel;
class QScrollArea;

namespace kbl {

class KblDocument;
class SchemaForm;
class SchemaModel;

class FormPage : public Page
{
    Q_OBJECT

public:
    FormPage(KblDocument *doc, SchemaModel *schema, const QString &heading, const QString &note,
             const QString &basePointer, const QStringList &sections = {}, QWidget *parent = nullptr);
    // The form pages by navigation key (metadata, settings, windows, macos, xkb, android, ios, chromeosKeyman,
    // targets): their heading, note and part of the file.
    static FormPage *create(const QString &key, KblDocument *doc, SchemaModel *schema);

    void select(const QString &pointer) override;
    QString selected() const { return m_selected; }

private:
    void syncVersionNote();

    KblDocument *m_doc;
    SchemaModel *m_schema;
    QString m_base;
    QStringList m_sections;
    QString m_selected;
    QScrollArea *m_scroll;
    QLabel *m_versionNote;
    QList<SchemaForm *> m_forms;
};

} // namespace kbl
