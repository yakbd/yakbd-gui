// The open .kbl.json document: its JSON tree, the file on disk, undo/redo, and the views the editor needs.
// It knows the format (SPEC.md) only; every Windows decision is the CLI's.
#pragma once

#include "jsontree.h"

#include <QObject>
#include <QUndoStack>
#include <QVariant>

#include <functional>

namespace kbl {

class SchemaModel;

struct Edit {
    QString parent;      // pointer of the container
    QString key;         // object member name (object parents)
    int index = -1;      // array position, or the member position in an object (-1 = append)
    JPtr before;         // null: the edit inserts
    JPtr after;          // null: the edit removes
    bool applied = false; // while a compound edit is planned: applied to the tree already
};

// Whether the system's fonts can draw every character of a label (src/kbllayout.cpp), and a label's code points.
bool renderable(const QString &text);
QString codePoints(const QString &text);

class KblDocument : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString filePath READ filePath NOTIFY filePathChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY filePathChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoStateChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoStateChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoStateChanged)
    Q_PROPERTY(QString redoText READ redoText NOTIFY undoStateChanged)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit KblDocument(QObject *parent = nullptr);

    QString filePath() const { return m_path; }
    QString displayName() const;
    bool loaded() const { return bool(m_doc.root); }
    bool dirty() const { return m_forceDirty || !m_undo.isClean(); }
    bool canUndo() const { return m_undo.canUndo(); }
    bool canRedo() const { return m_undo.canRedo(); }
    QString undoText() const { return m_undo.undoText(); }
    QString redoText() const { return m_undo.redoText(); }
    int revision() const { return m_revision; }
    QString lastError() const { return m_error; }
    QUndoStack *undoStack() { return &m_undo; }

    // Files
    Q_INVOKABLE bool open(const QString &path);
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QString &path);
    Q_INVOKABLE void newDocument();
    Q_INVOKABLE void close();
    bool loadBytes(const QByteArray &bytes, const QString &path, bool untitled);
    QByteArray bytes() const { return serialize(m_doc); }
    // Name for a temporary copy handed to the CLI.
    Q_INVOKABLE QString fileNameForCli() const;

    // Undo
    Q_INVOKABLE void undo() { m_undo.undo(); }
    Q_INVOKABLE void redo() { m_undo.redo(); }

    // Generic access by JSON Pointer
    JPtr node(const QString &pointer) const { return resolve(m_doc.root, pointer); }
    Q_INVOKABLE bool exists(const QString &pointer) const { return bool(node(pointer)); }
    Q_INVOKABLE QString typeAt(const QString &pointer) const;
    Q_INVOKABLE QVariant valueAt(const QString &pointer) const;
    Q_INVOKABLE QStringList keysAt(const QString &pointer) const;
    Q_INVOKABLE int countAt(const QString &pointer) const;
    Q_INVOKABLE QString jsonAt(const QString &pointer) const;
    Q_INVOKABLE QString setJsonAt(const QString &pointer, const QString &json, const QString &label = {});
    Q_INVOKABLE void setValueAt(const QString &pointer, const QVariant &value, const QString &label = {});
    Q_INVOKABLE void removeAt(const QString &pointer, const QString &label = {});
    Q_INVOKABLE void navigate(const QString &pointer) { emit navigateRequested(pointer); }

    // Outputs (SPEC §16): an output is added when its member of `targets` exists (`{}`: its default rules). The
    // members present, in file order; adding writes `{}` (and `targets` when absent), removing deletes the member
    // (and an emptied `targets`); each is one undo step. Clearing fields never removes an added output. Adding an output
    // of a later format (keyd: 0.13) also sets `kbl` and `$schema` to that format, in the same step.
    Q_INVOKABLE QStringList addedTargets() const { return keysAt(QStringLiteral("/targets")); }
    Q_INVOKABLE bool hasTarget(const QString &member) const { return addedTargets().contains(member); }
    Q_INVOKABLE bool addTarget(const QString &member, const QString &label = {});
    Q_INVOKABLE bool removeTarget(const QString &member, const QString &label = {});
    // Whether a pointer names an output's own member (/targets/<member>).
    static bool isTargetPointer(const QString &pointer);

    // The schema the generic edits follow (null: none). With one, a set that creates an object also creates the
    // object's other required members (SchemaModel::defaultFor), and clearing the last member of an optional object,
    // or a required member of one, removes the whole object: an edit never leaves a partial object behind.
    void setSchema(const SchemaModel *schema) { m_schema = schema; }
    // A one-step repair for the object at pointer that lacks required members: "Remove the empty keyboardType" for an
    // empty optional object, "Add subType 0" when every missing member has a value to create it with; empty: none.
    Q_INVOKABLE QString fixFor(const QString &pointer) const;
    Q_INVOKABLE bool applyFix(const QString &pointer);
    // A report entry's repair: its detail.fix (JSON Patch operations the CLI computed, yakbd-cli docs/report-file.md
    // §8) when every operation still applies, labelled from the operations ("Move NumLock/name to Pause/name, ...");
    // else the object repair at pointer above. Empty: none. Applying is one undo step.
    Q_INVOKABLE QString fixFor(const QString &pointer, const QString &detail) const;
    Q_INVOKABLE bool applyFix(const QString &pointer, const QString &detail);

    // Edits. Each call is one undo step.
    bool setNode(const QString &pointer, const JPtr &value, const QString &label);
    bool applyEdits(const std::vector<Edit> &edits, const QString &label);
    // Builds the edit that sets pointer to value, creating missing parents as objects.
    bool planSet(const QString &pointer, const JPtr &value, Edit *out) const;
    bool planRemove(const QString &pointer, Edit *out) const;

    // Layout views (format knowledge only)
    Q_INVOKABLE QVariantList layers() const;
    // The keyboard picture of a layer (keygeometry.h); allKeys: also the keys the layout does not use yet.
    Q_INVOKABLE QVariantList keyboardRows(int layer, bool allKeys = false) const;
    Q_INVOKABLE QVariantMap bindingAt(int layer, const QString &position) const;
    Q_INVOKABLE QVariantList bindingsForPosition(const QString &position) const;
    Q_INVOKABLE void setBinding(int layer, const QString &position, const QString &kind, const QString &value);
    Q_INVOKABLE QVariantMap positionInfo(const QString &position) const;
    Q_INVOKABLE QStringList deadKeyIds() const;
    Q_INVOKABLE QStringList keyIds() const;
    Q_INVOKABLE QVariantMap deadKeyInfo(const QString &id) const;
    Q_INVOKABLE QVariantList deadKeyEntries(const QString &id) const;
    Q_INVOKABLE void setDeadKeyEntry(const QString &id, int index, const QString &base, const QString &result);
    Q_INVOKABLE void addDeadKeyEntry(const QString &id, const QString &base, const QString &result);
    Q_INVOKABLE void removeDeadKeyEntry(const QString &id, int index);
    Q_INVOKABLE QString addDeadKey(const QString &id, const QString &spacing);
    Q_INVOKABLE void removeDeadKey(const QString &id);
    Q_INVOKABLE QString displayText(const QString &text) const;
    Q_INVOKABLE QString pointerFor(const QStringList &tokens) const { return joinPointer(tokens); }
    Q_INVOKABLE QStringList splitPointer(const QString &pointer) const { return kbl::splitPointer(pointer); }

    // Touch layouts (SPEC §9.4; src/kbltouch.cpp). Sets and layers by index; rows hold KeyIds, and a key's output,
    // width and gestures live on the Key (shared by every place the id is used).
    Q_INVOKABLE QVariantList touchSets() const;
    Q_INVOKABLE QVariantList touchLayers(int set) const;
    // {units, heightUnits, rowHeights, rows: [{index, y, height, keys: [{index, id, x, w, label, kind, hint, ...}]}]}:
    // x and w in key units of the widest row, y and height in row-height units.
    Q_INVOKABLE QVariantMap touchLayout(int set, int layer) const;
    Q_INVOKABLE QVariantMap touchKey(const QString &id) const;
    Q_INVOKABLE QStringList touchKeyIds() const;
    Q_INVOKABLE QVariantList flickSegments(const QString &id) const;
    Q_INVOKABLE void setTouchKeyValue(const QString &id, const QString &member, const QVariant &value);
    Q_INVOKABLE void setTouchKeyList(const QString &id, const QString &member, const QStringList &ids);
    Q_INVOKABLE void setFlickSegments(const QString &id, const QVariantList &segments);
    Q_INVOKABLE void placeTouchKey(int set, int layer, int row, int index, const QString &id);
    Q_INVOKABLE void insertTouchKey(int set, int layer, int row, int index, const QString &id);
    Q_INVOKABLE void removeTouchKey(int set, int layer, int row, int index);
    Q_INVOKABLE bool moveTouchKey(int set, int layer, int row, int index, int toRow, int toIndex);
    Q_INVOKABLE void insertTouchRow(int set, int layer, int index);
    Q_INVOKABLE void removeTouchRow(int set, int layer, int row);
    Q_INVOKABLE void moveTouchRow(int set, int layer, int row, int to);
    Q_INVOKABLE void setTouchRowHeight(int set, int layer, int row, double height);
    Q_INVOKABLE void addTouchSet();
    Q_INVOKABLE QString addTouchLayer(int set, const QString &id);

    // Merges values that another version of the document has and this one lacks (the CLI's "pin" output) as
    // one undo step; returns the number of values added. An output the document has not added (a member of
    // `targets` it lacks) is never added this way.
    int mergeMissing(const JPtr &other, const QString &label);
    // Sets each pointer of replace to other's value there (replacing what the document has; a pointer other lacks
    // is left alone) and adds the members of other's object at addMissing that the document lacks, as one undo step
    // (a fill from the CLI's output); returns the number of values set.
    int takeFrom(const JPtr &other, const QStringList &replace, const QString &addMissing, const QString &label);

    // The file's `kbl` value (the editor reads 0.12 and 0.13; only addTarget changes it).
    Q_INVOKABLE QString formatVersion() const;

signals:
    void filePathChanged();
    void loadedChanged();
    void dirtyChanged();
    void undoStateChanged();
    void changed();
    void lastErrorChanged();
    void navigateRequested(const QString &pointer);

private:
    friend class EditCommand;
    bool apply(const Edit &e, bool forward);
    void touched();
    void setError(const QString &e);
    void resetUndo();
    QString bindingDisplay(const JPtr &binding, QString *kind) const;
    JPtr fallbackBinding(int layer, const QString &position) const;
    JPtr touchKeyNode(const QString &id) const; // the key's definition, or the implied one; null for none
    QString touchLabel(const QString &id, const JPtr &key, QString *kind) const;
    int touchUses(const QString &id) const;
    // Plans the edits that turn key id into what change makes of a copy of it (writing an implied key's definition).
    bool keyEdits(const QString &id, const std::function<void(const JPtr &)> &change, std::vector<Edit> &edits) const;
    bool changeKey(const QString &id, const std::function<void(const JPtr &)> &change, const QString &label);
    void applyPlanned(std::vector<Edit> &edits);
    void rollBackPlanned(std::vector<Edit> &edits);
    bool planPatch(const QString &detail, std::vector<Edit> &edits, QString *label);
    void defineCharacterKey(const QString &id, std::vector<Edit> &edits);

    JDocument m_doc;
    QString m_path;
    bool m_untitled = true;
    bool m_forceDirty = false;
    QUndoStack m_undo;
    int m_revision = 0;
    QString m_error;
    const SchemaModel *m_schema = nullptr;
    // The members to add to the object at pointer (missing required ones and their values); false when one has none.
    bool missingRequired(const QString &pointer, const JPtr &object, std::vector<JMember> *out) const;
};

} // namespace kbl
