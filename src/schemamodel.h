// The bundled kbl JSON Schemas (formats 0.12 and 0.13, resources/schema/<version>/), read in file order, turned into
// field lists for generated forms, with the spec's known values (`kbl.known-values.json` beside each) for the fields
// that name a list. The editor reads formats 0.12 and 0.13 (SPEC §1.1: earlier formats are not read); the forms follow
// the open file's version.
#pragma once

#include "jsontree.h"

#include <QHash>
#include <QObject>
#include <QVariant>

namespace kbl {

class SchemaModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString schemaId READ schemaId NOTIFY versionChanged)

public:
    explicit SchemaModel(QObject *parent = nullptr);

    QString schemaId() const { return m_id; }
    // The format versions bundled, oldest first ("0.12", "0.13").
    static QStringList versions();
    // The newest bundled version: the schema of a new file and of an unknown `kbl`.
    static QString latestVersion();
    // The first bundled version from `version` on whose schema has the output `member` of `targets` (`version`
    // itself when it has it); "" when none does or `version` is not bundled.
    static QString versionForTarget(const QString &version, const QString &member);
    // The $id of a bundled version's schema (what a file of that version names in "$schema"), "" for none.
    static QString schemaIdOf(const QString &version);
    // Follows the schema of a version (the open file's `kbl`); an unknown or empty one takes the latest. Emits
    // versionChanged when the schema in use changes (forms rebuild their rows).
    void setVersion(const QString &version);
    QString version() const { return m_version; }

    // The fields of the object schema at a pointer into the schema (for example "/properties/metadata").
    // Each field: name, kind (string, boolean, integer, number, enum, enumSet, stringList, object, json),
    // description, required, pattern, minimum, maximum, options, schema (pointer of the field's schema), and
    // knownValues (a list of {value, label}, the value as text) when the spec names a list for the field.
    Q_INVOKABLE QVariantList fields(const QString &schemaPointer) const;
    // The schema pointer for a document pointer (follows properties, items and additionalProperties).
    Q_INVOKABLE QString schemaFor(const QString &documentPointer) const;
    Q_INVOKABLE QString describe(const QString &documentPointer) const;

    // The required members of the object at a document pointer, in the schema's order (empty when it has none or
    // the pointer has no object schema).
    QStringList requiredMembers(const QString &documentPointer) const;
    // Whether the member a document pointer names is required in its parent object.
    bool isRequired(const QString &documentPointer) const;
    // Whether the parent object's schema names the member as one of its properties (not a map entry or array item).
    bool isProperty(const QString &documentPointer) const;
    // The value the editor writes for a required member it creates: the schema's default, else its const, its first
    // enum value, its minimum (numbers), false, an empty array, or an object holding its own required members; null
    // when no such value can be valid (a string that must not be empty, a pattern), so the member stays absent.
    JPtr defaultFor(const QString &documentPointer) const;
    // Where the node at a schema pointer is written, after its $refs ("#/$defs/WindowsRegistration"): the keys of
    // the known-values file.
    QString canonical(const QString &schemaPointer) const;

    // Replaces the known values (the bytes of a kbl.known-values.json); false when they are not one.
    bool loadKnownValues(const QByteArray &json);
    // The canonical field pointers that have a list (for checks).
    QStringList knownValueFields() const { return m_known.keys(); }

signals:
    void knownValuesChanged(); // forms rebuild their rows
    void versionChanged();

private:
    void load(const QString &version);
    JPtr deref(const JPtr &n) const;
    JPtr at(const QString &schemaPointer) const; // the node at a schema pointer, through $refs
    JPtr schemaAt(const QString &documentPointer) const; // the schema of a document pointer, $refs merged; null: none
    QString m_id;
    QString m_version;
    JPtr m_root;
    QHash<QString, QVariantList> m_known; // canonical field pointer → [{value, label}]
};

} // namespace kbl
