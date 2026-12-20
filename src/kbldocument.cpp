#include "kbldocument.h"

#include "schemamodel.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QVersionNumber>

#include <algorithm>

#include <functional>

namespace kbl {

class EditCommand : public QUndoCommand
{
public:
    EditCommand(KblDocument *doc, std::vector<Edit> edits, const QString &text)
        : QUndoCommand(text), m_doc(doc), m_edits(std::move(edits))
    {
    }
    void redo() override
    {
        for (const Edit &e : m_edits)
            m_doc->apply(e, true);
        m_doc->touched();
    }
    void undo() override
    {
        for (auto it = m_edits.rbegin(); it != m_edits.rend(); ++it)
            m_doc->apply(*it, false);
        m_doc->touched();
    }

private:
    KblDocument *m_doc;
    std::vector<Edit> m_edits;
};

KblDocument::KblDocument(QObject *parent) : QObject(parent)
{
    connect(&m_undo, &QUndoStack::cleanChanged, this, &KblDocument::dirtyChanged);
    connect(&m_undo, &QUndoStack::canUndoChanged, this, &KblDocument::undoStateChanged);
    connect(&m_undo, &QUndoStack::canRedoChanged, this, &KblDocument::undoStateChanged);
    connect(&m_undo, &QUndoStack::undoTextChanged, this, &KblDocument::undoStateChanged);
    connect(&m_undo, &QUndoStack::redoTextChanged, this, &KblDocument::undoStateChanged);
}

QString KblDocument::displayName() const
{
    if (!loaded())
        return {};
    if (m_path.isEmpty())
        return tr("Untitled");
    return QFileInfo(m_path).fileName();
}

QString KblDocument::fileNameForCli() const
{
    QString name = m_path.isEmpty() ? QStringLiteral("untitled.kbl.json") : QFileInfo(m_path).fileName();
    if (!name.endsWith(QLatin1String(".kbl.json")))
        name = QFileInfo(name).completeBaseName() + QStringLiteral(".kbl.json");
    return name;
}

void KblDocument::setError(const QString &e)
{
    m_error = e;
    emit lastErrorChanged();
}

void KblDocument::resetUndo()
{
    m_undo.clear();
    m_undo.setClean();
    emit undoStateChanged();
}

bool KblDocument::loadBytes(const QByteArray &bytes, const QString &path, bool untitled)
{
    ParseError err;
    JDocument d = parseDocument(bytes, &err);
    if (!d.root) {
        setError(tr("%1, line %2, column %3: %4")
                     .arg(QFileInfo(path).fileName())
                     .arg(err.line)
                     .arg(err.column)
                     .arg(err.message));
        return false;
    }
    if (d.root->type != JNode::Object) {
        setError(tr("%1: a .kbl.json file holds one JSON object").arg(QFileInfo(path).fileName()));
        return false;
    }
    const bool wasLoaded = loaded();
    m_doc = d;
    m_untitled = untitled;
    m_path = untitled ? QString() : path;
    m_forceDirty = untitled;
    resetUndo();
    setError({});
    ++m_revision;
    emit filePathChanged();
    if (!wasLoaded)
        emit loadedChanged();
    emit dirtyChanged();
    emit changed();
    return true;
}

bool KblDocument::open(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        setError(tr("Cannot open %1: %2").arg(path, f.errorString()));
        return false;
    }
    return loadBytes(f.readAll(), QFileInfo(path).absoluteFilePath(), false);
}

bool KblDocument::saveAs(const QString &path)
{
    if (!loaded())
        return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        setError(tr("Cannot write %1: %2").arg(path, f.errorString()));
        return false;
    }
    f.write(bytes());
    if (!f.commit()) {
        setError(tr("Cannot write %1: %2").arg(path, f.errorString()));
        return false;
    }
    m_path = QFileInfo(path).absoluteFilePath();
    m_untitled = false;
    m_forceDirty = false;
    m_undo.setClean();
    setError({});
    emit filePathChanged();
    emit dirtyChanged();
    return true;
}

bool KblDocument::save()
{
    if (m_path.isEmpty()) {
        setError(tr("The document has no file name yet"));
        return false;
    }
    return saveAs(m_path);
}

void KblDocument::newDocument()
{
    QFile f(QStringLiteral(":/yakbd/templates/new.kbl.json"));
    if (f.open(QIODevice::ReadOnly))
        loadBytes(f.readAll(), QString(), true);
}

void KblDocument::close()
{
    const bool wasLoaded = loaded();
    m_doc = JDocument();
    m_path.clear();
    m_forceDirty = false;
    resetUndo();
    ++m_revision;
    emit filePathChanged();
    if (wasLoaded)
        emit loadedChanged();
    emit dirtyChanged();
    emit changed();
}

void KblDocument::touched()
{
    ++m_revision;
    emit changed();
}

// ---------------------------------------------------------------------------------------------------------------
// Edits

static bool parseIndex(const QString &t, int *out)
{
    bool ok = false;
    const int v = t.toInt(&ok);
    if (!ok || v < 0 || (t.size() > 1 && t[0] == QLatin1Char('0')))
        return false;
    *out = v;
    return true;
}

bool KblDocument::planSet(const QString &pointer, const JPtr &value, Edit *out) const
{
    if (!loaded())
        return false;
    bool ok = false;
    QStringList tokens = kbl::splitPointer(pointer, &ok);
    if (!ok || tokens.isEmpty())
        return false;
    // A value inside an output the file has not added would add it: only addTarget (or the whole member) adds one.
    if (tokens.size() > 2 && tokens[0] == QLatin1String("targets")
        && !node(QStringLiteral("/targets/") + escapePointerToken(tokens[1])))
        return false;
    // Find the deepest existing container on the path.
    JPtr cur = m_doc.root;
    int depth = 0;
    for (; depth < tokens.size() - 1; ++depth) {
        JPtr next;
        if (cur->type == JNode::Object)
            next = cur->member(tokens[depth]);
        else if (cur->type == JNode::Array) {
            int i = 0;
            if (parseIndex(tokens[depth], &i) && i < int(cur->items.size()))
                next = cur->items[size_t(i)];
        }
        if (!next || !next->isContainer())
            break;
        cur = next;
    }
    // Wrap the value in fresh objects for the missing part of the path, each with its other required members.
    JPtr v = value;
    for (int i = tokens.size() - 1; i > depth; --i) {
        JPtr o = JNode::makeObject();
        o->members.push_back(JMember{tokens[i], quoteString(tokens[i]), -1, v});
        std::vector<JMember> missing;
        if (missingRequired(joinPointer(tokens.mid(0, i)), o, &missing))
            o->members.insert(o->members.end(), missing.begin(), missing.end());
        v = o;
    }
    Edit e;
    e.parent = joinPointer(tokens.mid(0, depth));
    const QString key = tokens[depth];
    if (cur->type == JNode::Object) {
        e.key = key;
        const int at = cur->indexOf(key);
        e.index = at;
        e.before = at >= 0 ? cur->members[size_t(at)].value : JPtr();
        if (e.before && depth < tokens.size() - 1)
            return false; // a scalar is in the way
    } else if (cur->type == JNode::Array) {
        if (depth < tokens.size() - 1)
            return false;
        int i = 0;
        if (key == QLatin1String("-"))
            i = int(cur->items.size());
        else if (!parseIndex(key, &i) || i > int(cur->items.size()))
            return false;
        e.index = i;
        e.before = i < int(cur->items.size()) ? cur->items[size_t(i)] : JPtr();
    } else {
        return false;
    }
    e.after = v;
    *out = e;
    return true;
}

bool KblDocument::planRemove(const QString &pointer, Edit *out) const
{
    bool ok = false;
    QStringList tokens = kbl::splitPointer(pointer, &ok);
    if (!ok || tokens.isEmpty() || !node(pointer))
        return false;
    Edit e;
    e.parent = joinPointer(tokens.mid(0, tokens.size() - 1));
    JPtr parent = node(e.parent);
    const QString key = tokens.last();
    if (parent->type == JNode::Object) {
        e.key = key;
        e.index = parent->indexOf(key);
        e.before = parent->members[size_t(e.index)].value;
    } else {
        parseIndex(key, &e.index);
        e.before = parent->items[size_t(e.index)];
    }
    *out = e;
    return true;
}

bool KblDocument::apply(const Edit &e, bool forward)
{
    JPtr parent = node(e.parent);
    if (!parent || !parent->isContainer())
        return false;
    const JPtr from = forward ? e.before : e.after;
    const JPtr to = forward ? e.after : e.before;
    if (parent->type == JNode::Object) {
        if (!from) { // insert
            JMember m{e.key, quoteString(e.key), -1, to};
            // A member that existed in the file keeps its original key text and position.
            for (const auto &om : parent->origMembers)
                if (om.key == e.key && om.value == to)
                    m = om;
            const int at = e.index < 0 || e.index > int(parent->members.size()) ? int(parent->members.size())
                                                                                  : e.index;
            parent->members.insert(parent->members.begin() + at, m);
        } else {
            const int at = parent->indexOf(e.key);
            if (at < 0)
                return false;
            if (!to)
                parent->members.erase(parent->members.begin() + at);
            else
                parent->members[size_t(at)].value = to;
        }
    } else {
        if (!from)
            parent->items.insert(parent->items.begin() + std::min<size_t>(size_t(e.index), parent->items.size()), to);
        else if (!to)
            parent->items.erase(parent->items.begin() + e.index);
        else
            parent->items[size_t(e.index)] = to;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Format version (SPEC §1.1): the editor opens 0.12 and 0.13 files (MainWindow::openPath). Only addTarget changes
// `kbl`: an output of a later format raises the file to it.

QString KblDocument::formatVersion() const
{
    JPtr k = node(QStringLiteral("/kbl"));
    return k && k->type == JNode::String ? k->str : QString();
}

bool KblDocument::applyEdits(const std::vector<Edit> &edits, const QString &label)
{
    if (edits.empty())
        return false;
    m_undo.push(new EditCommand(this, edits, label)); // push() runs redo()
    return true;
}

bool KblDocument::setNode(const QString &pointer, const JPtr &value, const QString &label)
{
    Edit e;
    if (!planSet(pointer, value, &e))
        return false;
    if (e.before && sameValue(*e.before, *value) && e.before->type == value->type)
        return false; // no change, no undo step
    return applyEdits({e}, label.isEmpty() ? tr("Edit %1").arg(pointer) : label);
}

// ---------------------------------------------------------------------------------------------------------------
// Generic access

QString KblDocument::typeAt(const QString &pointer) const
{
    JPtr n = node(pointer);
    if (!n)
        return {};
    switch (n->type) {
    case JNode::Null: return QStringLiteral("null");
    case JNode::Bool: return QStringLiteral("boolean");
    case JNode::Number: return QStringLiteral("number");
    case JNode::String: return QStringLiteral("string");
    case JNode::Array: return QStringLiteral("array");
    case JNode::Object: return QStringLiteral("object");
    }
    return {};
}

QVariant KblDocument::valueAt(const QString &pointer) const
{
    JPtr n = node(pointer);
    if (!n)
        return {};
    switch (n->type) {
    case JNode::Bool: return n->boolean;
    case JNode::Number: return n->number;
    case JNode::String: return n->str;
    default: return {};
    }
}

QStringList KblDocument::keysAt(const QString &pointer) const
{
    QStringList out;
    JPtr n = node(pointer);
    if (n && n->type == JNode::Object)
        for (const auto &m : n->members)
            out << m.key;
    return out;
}

int KblDocument::countAt(const QString &pointer) const
{
    JPtr n = node(pointer);
    return n ? n->childCount() : 0;
}

QString KblDocument::jsonAt(const QString &pointer) const
{
    JPtr n = node(pointer);
    if (!n)
        return {};
    return QString::fromUtf8(serializeValue(*n->deepCopy()));
}

QString KblDocument::setJsonAt(const QString &pointer, const QString &json, const QString &label)
{
    ParseError err;
    JPtr v = parseValue(json.toUtf8(), &err);
    if (!v)
        return tr("line %1, column %2: %3").arg(err.line).arg(err.column).arg(err.message);
    if (pointer.isEmpty())
        return tr("The whole document cannot be replaced here");
    if (!setNode(pointer, v, label))
        return exists(pointer) ? QString() : tr("Cannot set %1").arg(pointer);
    return {};
}

void KblDocument::setValueAt(const QString &pointer, const QVariant &value, const QString &label)
{
    JPtr v;
    switch (value.typeId()) {
    case QMetaType::Bool: v = JNode::makeBool(value.toBool()); break;
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::Double: v = JNode::makeNumber(value.toDouble()); break;
    case QMetaType::QString: v = JNode::makeString(value.toString()); break;
    case QMetaType::QStringList:
    case QMetaType::QVariantList: {
        v = JNode::makeArray();
        for (const QVariant &item : value.toList())
            v->items.push_back(JNode::makeString(item.toString()));
        break;
    }
    default:
        if (!value.isValid()) {
            removeAt(pointer, label);
            return;
        }
        v = JNode::makeString(value.toString());
    }
    setNode(pointer, v, label);
}

void KblDocument::removeAt(const QString &pointer, const QString &label)
{
    // Clearing a required member of an optional object, or its last member, removes the object: no partial object.
    // Only an object that is a schema property: an array item or a map entry stays (its own editor removes it), and
    // an added output (/targets/<member>) stays added with no fields (its default rules).
    QString target = pointer;
    if (m_schema && m_schema->isProperty(pointer)) {
        QStringList t = kbl::splitPointer(pointer);
        t.removeLast();
        const QString parent = joinPointer(t);
        JPtr p = node(parent);
        if (!t.isEmpty() && p && p->type == JNode::Object && m_schema->isProperty(parent) && !m_schema->isRequired(parent)
            && !isTargetPointer(parent)
            && (m_schema->isRequired(pointer) || (p->members.size() == 1 && node(pointer))))
            target = parent;
    }
    Edit e;
    if (planRemove(target, &e))
        applyEdits({e}, label.isEmpty() ? tr("Remove %1").arg(pointer) : label);
}

bool KblDocument::isTargetPointer(const QString &pointer)
{
    const QStringList t = kbl::splitPointer(pointer);
    return t.size() == 2 && t[0] == QLatin1String("targets");
}

bool KblDocument::addTarget(const QString &member, const QString &label)
{
    const QString pointer = QStringLiteral("/targets/") + escapePointerToken(member);
    if (!loaded() || member.isEmpty() || exists(pointer))
        return false;
    // `targets` holds objects only: a non-object there is the JSON page's to fix.
    if (JPtr t = node(QStringLiteral("/targets")); t && t->type != JNode::Object)
        return false;
    // An output of a later format (keyd, new in 0.13) raises the file to that format in the same step: `kbl` and
    // `$schema` name it (SPEC §1.1). A file whose format has the output keeps its version.
    std::vector<Edit> edits;
    const QString version = formatVersion();
    const QString needs = SchemaModel::versionForTarget(version, member);
    if (!needs.isEmpty() && needs != version) {
        Edit kbl;
        if (!planSet(QStringLiteral("/kbl"), JNode::makeString(needs), &kbl))
            return false;
        edits.push_back(kbl);
        if (exists(QStringLiteral("/$schema"))) {
            Edit id;
            if (!planSet(QStringLiteral("/$schema"), JNode::makeString(SchemaModel::schemaIdOf(needs)), &id))
                return false;
            edits.push_back(id);
        }
    }
    Edit e;
    if (!planSet(pointer, JNode::makeObject(), &e))
        return false;
    edits.push_back(e);
    return applyEdits(edits, label.isEmpty() ? tr("Add %1").arg(member) : label);
}

bool KblDocument::removeTarget(const QString &member, const QString &label)
{
    const QString pointer = QStringLiteral("/targets/") + escapePointerToken(member);
    if (!loaded() || !exists(pointer))
        return false;
    // The last output takes `targets` with it: a file without outputs has no `targets`, as a new one.
    const QString remove = addedTargets().size() == 1 ? QStringLiteral("/targets") : pointer;
    Edit e;
    return planRemove(remove, &e) && applyEdits({e}, label.isEmpty() ? tr("Remove %1").arg(member) : label);
}

bool KblDocument::missingRequired(const QString &pointer, const JPtr &object, std::vector<JMember> *out) const
{
    if (!m_schema || !object || object->type != JNode::Object)
        return false;
    for (const QString &k : m_schema->requiredMembers(pointer)) {
        if (object->member(k))
            continue;
        JPtr v = m_schema->defaultFor(pointer + QLatin1Char('/') + escapePointerToken(k));
        if (!v)
            return false;
        out->push_back(JMember{k, quoteString(k), -1, v});
    }
    return true;
}

QString KblDocument::fixFor(const QString &pointer) const
{
    JPtr o = node(pointer);
    if (!m_schema || pointer.isEmpty() || !o || o->type != JNode::Object)
        return {};
    std::vector<JMember> missing;
    const bool canAdd = missingRequired(pointer, o, &missing);
    if (missing.empty() && canAdd)
        return {}; // nothing is missing
    const QString name = kbl::splitPointer(pointer).last();
    if (o->members.empty() && !m_schema->isRequired(pointer)) {
        if (isTargetPointer(pointer))
            return {}; // an added output with its default rules
        return tr("Remove the empty %1").arg(name);
    }
    if (!canAdd)
        return {};
    QStringList parts;
    for (const JMember &m : missing)
        parts << QStringLiteral("%1 %2").arg(m.key, QString::fromUtf8(serializeValue(*m.value, {}, true)));
    return tr("Add %1").arg(parts.join(QStringLiteral(", ")));
}

bool KblDocument::applyFix(const QString &pointer)
{
    const QString label = fixFor(pointer);
    if (label.isEmpty())
        return false;
    JPtr o = node(pointer);
    std::vector<JMember> missing;
    if (o->members.empty() && !m_schema->isRequired(pointer)) {
        Edit e;
        return planRemove(pointer, &e) && applyEdits({e}, label);
    }
    missingRequired(pointer, o, &missing);
    // Only the new members are new: the object's own members keep their bytes.
    std::vector<Edit> edits;
    for (const JMember &m : missing) {
        Edit e;
        e.parent = pointer;
        e.key = m.key;
        e.after = m.value;
        edits.push_back(e);
    }
    return applyEdits(edits, label);
}

// A report entry's detail.fix (yakbd-cli docs/report-file.md §8): JSON Patch operations (add, remove, replace, move)
// on the document, each planned against the tree with the earlier ones applied. The edits are left applied (marked
// applied, for rollBackPlanned); false, with everything rolled back, when one does not apply to this document.
bool KblDocument::planPatch(const QString &detail, std::vector<Edit> &edits, QString *label)
{
    const QJsonArray ops = QJsonDocument::fromJson(detail.toUtf8()).object().value(QStringLiteral("fix")).toArray();
    if (!loaded() || ops.isEmpty())
        return false;
    QStringList pointers, parts;
    const auto step = [&](bool ok, const Edit &e) {
        if (ok) {
            edits.push_back(e);
            apply(edits.back(), true);
            edits.back().applied = true;
        }
        return ok;
    };
    // add and replace and a move's target: the parent must exist (planSet would create it).
    const auto set = [&](const QString &ptr, const JPtr &v, bool mustExist) {
        QStringList t = kbl::splitPointer(ptr);
        if (t.isEmpty() || !v || (mustExist && !node(ptr)))
            return false;
        t.removeLast();
        JPtr parent = node(joinPointer(t));
        Edit e;
        return parent && parent->isContainer() && planSet(ptr, v, &e) && step(true, e);
    };
    bool ok = true;
    for (const QJsonValue &opv : ops) {
        const QJsonObject op = opv.toObject();
        const QString kind = op.value(QStringLiteral("op")).toString();
        const QString path = op.value(QStringLiteral("path")).toString();
        const QString from = op.value(QStringLiteral("from")).toString();
        if (kind == QLatin1String("remove")) {
            Edit e;
            ok = step(planRemove(path, &e), e);
            parts << tr("remove %1");
        } else if (kind == QLatin1String("add") || kind == QLatin1String("replace")) {
            const QJsonValue v = op.value(QStringLiteral("value"));
            const QByteArray bytes = v.isObject()  ? QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)
                                     : v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)
                                                   : QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact).mid(1).chopped(1);
            ok = !v.isUndefined() && set(path, parseValue(bytes, nullptr), kind == QLatin1String("replace"));
            parts << (kind == QLatin1String("add") ? tr("add %1") : tr("set %1"));
        } else if (kind == QLatin1String("move")) {
            JPtr v = node(from);
            Edit e;
            ok = v && !path.startsWith(from + QLatin1Char('/')) && step(planRemove(from, &e), e) && set(path, v, false);
            parts << tr("move %1 to %2");
            pointers << from;
        } else {
            ok = false;
        }
        pointers << path;
        if (!ok)
            break;
    }
    if (!ok) {
        rollBackPlanned(edits);
        edits.clear();
        return false;
    }
    if (label) {
        // The pointers without the part every one shares ("/positions/"): "move NumLock/name to Pause/name, ...".
        QString common = pointers.first().left(pointers.first().lastIndexOf(QLatin1Char('/')) + 1);
        for (const QString &p : pointers)
            while (!common.isEmpty() && !p.startsWith(common))
                common = common.left(common.lastIndexOf(QLatin1Char('/'), -2) + 1);
        int next = 0;
        for (QString &part : parts) {
            part = part.arg(pointers[next++].mid(common.size()));
            if (part.contains(QLatin1String("%2")))
                part = part.arg(pointers[next++].mid(common.size()));
        }
        QString text = parts.join(QStringLiteral(", "));
        text[0] = text[0].toUpper();
        *label = text;
    }
    return true;
}

QString KblDocument::fixFor(const QString &pointer, const QString &detail) const
{
    if (!detail.isEmpty()) {
        // Planned on the tree and rolled back at once: the document is unchanged when this returns.
        auto *self = const_cast<KblDocument *>(this);
        std::vector<Edit> edits;
        QString label;
        if (self->planPatch(detail, edits, &label)) {
            self->rollBackPlanned(edits);
            return label;
        }
    }
    return fixFor(pointer);
}

bool KblDocument::applyFix(const QString &pointer, const QString &detail)
{
    std::vector<Edit> edits;
    QString label;
    if (!detail.isEmpty() && planPatch(detail, edits, &label)) {
        rollBackPlanned(edits);
        return applyEdits(edits, label);
    }
    return applyFix(pointer);
}

// Adds what `other` has and this document lacks, deepest missing node first: values present in both stay.
int KblDocument::mergeMissing(const JPtr &other, const QString &label)
{
    if (!loaded() || !other)
        return 0;
    std::vector<Edit> edits;
    int added = 0;
    std::function<void(const JPtr &, const QString &)> walk = [&](const JPtr &o, const QString &ptr) {
        if (o->type != JNode::Object)
            return;
        for (const auto &m : o->members) {
            const QString child = ptr + QLatin1Char('/') + escapePointerToken(m.key);
            JPtr mine = node(child);
            if (!mine) {
                if (isTargetPointer(child) || child == QLatin1String("/targets"))
                    continue; // never adds an output
                Edit e;
                if (planSet(child, m.value->deepCopy(), &e)) {
                    apply(e, true); // applied now so that later siblings see their parent
                    edits.push_back(e);
                    ++added;
                }
            } else if (mine->type == JNode::Object && m.value->type == JNode::Object) {
                walk(m.value, child);
            }
        }
    };
    walk(other, QString());
    if (edits.empty())
        return 0;
    // Roll back, then push as one command (push re-applies).
    for (auto it = edits.rbegin(); it != edits.rend(); ++it)
        apply(*it, false);
    applyEdits(edits, label);
    return added;
}


int KblDocument::takeFrom(const JPtr &other, const QStringList &replace, const QString &addMissing, const QString &label)
{
    if (!loaded() || !other)
        return 0;
    std::vector<Edit> edits;
    int set = 0;
    auto put = [&](const QString &pointer, const JPtr &value) {
        Edit e;
        if (planSet(pointer, value->deepCopy(), &e)) {
            apply(e, true); // applied now so that later values see their parents
            edits.push_back(e);
            ++set;
        }
    };
    for (const QString &p : replace) {
        const JPtr v = resolve(other, p);
        const JPtr mine = node(p);
        if (v && !(mine && serializeValue(*mine) == serializeValue(*v)))
            put(p, v);
    }
    if (const JPtr o = addMissing.isEmpty() ? JPtr() : resolve(other, addMissing); o && o->type == JNode::Object)
        for (const auto &m : o->members) {
            const QString child = addMissing + QLatin1Char('/') + escapePointerToken(m.key);
            if (!node(child))
                put(child, m.value);
        }
    if (edits.empty())
        return 0;
    for (auto it = edits.rbegin(); it != edits.rend(); ++it)
        apply(*it, false);
    applyEdits(edits, label);
    return set;
}

} // namespace kbl
