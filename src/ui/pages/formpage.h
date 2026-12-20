// A page of fields generated from the schema: Metadata, Behaviour and the target pages. One object of the file
// (basePointer), or several as sections (basePointer/section each).
#pragma once

#include "ui/page.h"

#include <QStringList>

class QLabel;
class QScrollArea;
class QVBoxLayout;

namespace kbl {

class KblDocument;
class SchemaForm;
class SchemaModel;

class FormPage : public Page
{
    Q_OBJECT

public:
    FormPage(KblDocument *doc, SchemaModel *schema, const QString &heading, const QString &note,
             const QString &basePointer, const QStringList &sections = {}, const QStringList &omit = {},
             QWidget *parent = nullptr);
    // The form pages by navigation key (metadata, settings, hostLayout, and each output by its member of `targets`:
    // windows, klc, cldr, macos, xkb, android, androidime, ios, chromeos, keyman, qmk, via, vial, kanata, dof, akl,
    // kbdgen, keyd): their heading, note and part of the file.
    static FormPage *create(const QString &key, KblDocument *doc, SchemaModel *schema);
    // What an output page says about empty fields.
    static QString outputNote(bool build);
    // Adds a widget at the end of the page, below the fields (an output page's Remove button).
    void addFooter(QWidget *widget);

    // Adds a section of the page's own below the generated fields (atTop: above them, under the note); select() of
    // pointer or below it focuses the section's first field.
    void addSection(QWidget *section, const QString &pointer, bool atTop = false);
    void select(const QString &pointer) override;
    QString selected() const { return m_selected; }

private:
    QString m_selected;
    QScrollArea *m_scroll;
    QList<SchemaForm *> m_forms;
    QVBoxLayout *m_content = nullptr;
    QList<std::pair<QString, QWidget *>> m_sections;
};

} // namespace kbl
