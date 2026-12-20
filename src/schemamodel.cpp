#include "schemamodel.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace kbl {

SchemaModel::SchemaModel(QObject *parent) : QObject(parent)
{
    load(latestVersion());
}

QStringList SchemaModel::versions()
{
    return {QStringLiteral("0.12"), QStringLiteral("0.13")};
}

QString SchemaModel::latestVersion()
{
    return versions().constLast();
}

static JPtr readSchema(const QString &version)
{
    QFile f(QStringLiteral(":/yakbd/schema/%1/kbl.schema.json").arg(version));
    ParseError e;
    return f.open(QIODevice::ReadOnly) ? parseValue(f.readAll(), &e) : JPtr();
}

static bool schemaHasTarget(const JPtr &root, const QString &member)
{
    // properties/targets (through one $ref, #/$defs/Targets), then its properties/<member>.
    JPtr t = root ? root->member(QStringLiteral("properties")) : JPtr();
    t = t ? t->member(QStringLiteral("targets")) : JPtr();
    if (JPtr ref = t ? t->member(QStringLiteral("$ref")) : JPtr(); ref && ref->str.startsWith(QLatin1Char('#')))
        t = resolve(root, ref->str.mid(1));
    t = t ? t->member(QStringLiteral("properties")) : JPtr();
    return t && t->member(member);
}

QString SchemaModel::versionForTarget(const QString &version, const QString &member)
{
    const QStringList all = versions();
    const int from = all.indexOf(version);
    if (from < 0)
        return {};
    for (int i = from; i < all.size(); ++i)
        if (schemaHasTarget(readSchema(all[i]), member))
            return all[i];
    return {};
}

QString SchemaModel::schemaIdOf(const QString &version)
{
    if (!versions().contains(version))
        return {};
    const JPtr root = readSchema(version);
    const JPtr id = root ? root->member(QStringLiteral("$id")) : JPtr();
    return id ? id->str : QString();
}

void SchemaModel::load(const QString &version)
{
    m_version = version;
    m_root = readSchema(version);
    m_id.clear();
    if (m_root)
        if (JPtr id = m_root->member(QStringLiteral("$id")))
            m_id = id->str;
    if (QFile k(QStringLiteral(":/yakbd/schema/%1/kbl.known-values.json").arg(version)); k.open(QIODevice::ReadOnly))
        loadKnownValues(k.readAll());
}

void SchemaModel::setVersion(const QString &version)
{
    const QString v = versions().contains(version) ? version : latestVersion();
    if (v == m_version)
        return;
    load(v);
    emit versionChanged();
}

bool SchemaModel::loadKnownValues(const QByteArray &json)
{
    // {"specVersion": "0.4", "fields": {"<canonical pointer>": "<list id>"}, "lists": {"<id>": {..., "values":
    // [{"value": "0438" or 4, "label": "...", "tag": "..."}]}}} (the spec's tools/known-values.ts).
    const QJsonDocument d = QJsonDocument::fromJson(json);
    if (!d.isObject())
        return false;
    const QJsonObject root = d.object();
    const QJsonObject lists = root.value(QStringLiteral("lists")).toObject();
    const QJsonObject fieldLists = root.value(QStringLiteral("fields")).toObject();
    if (lists.isEmpty() || fieldLists.isEmpty())
        return false;
    m_known.clear();
    for (auto it = fieldLists.begin(); it != fieldLists.end(); ++it) {
        QVariantList values;
        for (const QJsonValue &v : lists.value(it.value().toString()).toObject().value(QStringLiteral("values")).toArray()) {
            const QJsonValue value = v.toObject().value(QStringLiteral("value"));
            const QString text = value.isDouble() ? QString::number(value.toDouble(), 'g', 17) : value.toString();
            if (text.isEmpty())
                continue;
            values << QVariantMap{{QStringLiteral("value"), text},
                                  {QStringLiteral("label"), v.toObject().value(QStringLiteral("label")).toString()}};
        }
        if (!values.isEmpty())
            m_known.insert(it.key(), values);
    }
    emit knownValuesChanged();
    return true;
}

QString SchemaModel::canonical(const QString &schemaPointer) const
{
    if (!m_root)
        return {};
    JPtr cur = m_root;
    QString path;
    auto follow = [&] {
        for (int guard = 0; cur && guard < 8; ++guard) {
            JPtr ref = cur->member(QStringLiteral("$ref"));
            if (!ref || !ref->str.startsWith(QLatin1Char('#')))
                break;
            JPtr target = resolve(m_root, ref->str.mid(1));
            if (!target)
                break;
            cur = target;
            path = ref->str.mid(1);
        }
    };
    for (const QString &t : splitPointer(schemaPointer)) {
        if (!cur)
            return {};
        const QString step = QLatin1Char('/') + escapePointerToken(t);
        JPtr next = resolve(cur, step);
        if (!next) {
            follow();
            next = cur ? resolve(cur, step) : JPtr();
        }
        path += step;
        cur = next;
    }
    if (!cur)
        return {};
    follow();
    return QLatin1Char('#') + path;
}

JPtr SchemaModel::deref(const JPtr &n) const
{
    JPtr cur = n;
    for (int guard = 0; cur && guard < 8; ++guard) {
        JPtr ref = cur->member(QStringLiteral("$ref"));
        if (!ref || !ref->str.startsWith(QLatin1Char('#')))
            break;
        JPtr target = resolve(m_root, ref->str.mid(1));
        if (!target)
            break;
        // A $ref with siblings (description): merge, the siblings win.
        JPtr merged = target->deepCopy();
        for (const auto &m : cur->members)
            if (m.key != QLatin1String("$ref")) {
                const int at = merged->indexOf(m.key);
                if (at >= 0)
                    merged->members[size_t(at)].value = m.value;
                else
                    merged->members.push_back(m);
            }
        cur = merged;
    }
    return cur;
}

JPtr SchemaModel::at(const QString &schemaPointer) const
{
    // A pointer may run through a $ref (/properties/targets/properties/windows/properties/dllName, where windows is a
    // $ref to a $defs entry): a token the node lacks is looked up in what the node refers to.
    JPtr cur = m_root;
    for (const QString &t : splitPointer(schemaPointer)) {
        if (!cur)
            return {};
        const QString step = QLatin1Char('/') + escapePointerToken(t);
        JPtr next = resolve(cur, step);
        if (!next)
            if (JPtr target = deref(cur); target && target != cur)
                next = resolve(target, step);
        cur = next;
    }
    return cur;
}

static QString str(const JPtr &n, const char *key)
{
    JPtr v = n ? n->member(QLatin1String(key)) : JPtr();
    return v && v->type == JNode::String ? v->str : QString();
}

QVariantList SchemaModel::fields(const QString &schemaPointer) const
{
    QVariantList out;
    if (!m_root)
        return out;
    JPtr obj = deref(at(schemaPointer));
    if (!obj)
        return out;
    JPtr props = obj->member(QStringLiteral("properties"));
    if (!props || props->type != JNode::Object)
        return out;
    QStringList required;
    if (JPtr r = obj->member(QStringLiteral("required")); r && r->type == JNode::Array)
        for (const auto &x : r->items)
            required << x->str;
    const QString objCanon = m_known.isEmpty() ? QString() : canonical(schemaPointer);
    for (const auto &m : props->members) {
        const QString fieldPtr = schemaPointer + QStringLiteral("/properties/") + escapePointerToken(m.key);
        JPtr f = deref(m.value);
        QVariantMap field;
        field[QStringLiteral("name")] = m.key;
        field[QStringLiteral("schema")] = fieldPtr;
        field[QStringLiteral("description")] = str(f, "description");
        field[QStringLiteral("required")] = required.contains(m.key);
        field[QStringLiteral("pattern")] = str(f, "pattern");
        const QString type = str(f, "type");
        QString kind = QStringLiteral("json");
        JPtr en = f->member(QStringLiteral("enum"));
        if (en && en->type == JNode::Array) {
            QStringList opts;
            for (const auto &x : en->items)
                opts << x->str;
            field[QStringLiteral("options")] = opts;
            kind = QStringLiteral("enum");
        } else if (type == QLatin1String("string")) {
            kind = QStringLiteral("string");
        } else if (type == QLatin1String("boolean")) {
            kind = QStringLiteral("boolean");
        } else if (type == QLatin1String("integer") || type == QLatin1String("number")) {
            kind = type;
            if (JPtr mn = f->member(QStringLiteral("minimum")))
                field[QStringLiteral("minimum")] = mn->number;
            if (JPtr mx = f->member(QStringLiteral("maximum")))
                field[QStringLiteral("maximum")] = mx->number;
        } else if (type == QLatin1String("object") && f->member(QStringLiteral("properties"))) {
            kind = QStringLiteral("object");
        } else if (type == QLatin1String("array")) {
            JPtr items = deref(f->member(QStringLiteral("items")));
            JPtr ien = items ? items->member(QStringLiteral("enum")) : JPtr();
            if (ien && ien->type == JNode::Array) {
                QStringList opts;
                for (const auto &x : ien->items)
                    opts << x->str;
                field[QStringLiteral("options")] = opts;
                kind = QStringLiteral("enumSet");
            } else if (items && str(items, "type") == QLatin1String("string")) {
                kind = QStringLiteral("stringList");
            }
        }
        field[QStringLiteral("kind")] = kind;
        if (!objCanon.isEmpty()) {
            // The list is named where the field is written: at the property, or at the $defs entry it refers to.
            auto list = m_known.constFind(objCanon + QStringLiteral("/properties/") + escapePointerToken(m.key));
            if (list == m_known.constEnd())
                list = m_known.constFind(canonical(fieldPtr));
            if (list != m_known.constEnd())
                field[QStringLiteral("knownValues")] = *list;
        }
        out << field;
    }
    return out;
}

QString SchemaModel::schemaFor(const QString &documentPointer) const
{
    QString ptr;
    JPtr cur = m_root;
    for (const QString &t : kbl::splitPointer(documentPointer)) {
        cur = deref(cur);
        if (!cur)
            return {};
        if (JPtr props = cur->member(QStringLiteral("properties")); props && props->member(t)) {
            ptr += QStringLiteral("/properties/") + escapePointerToken(t);
            cur = props->member(t);
        } else if (JPtr items = cur->member(QStringLiteral("items"))) {
            ptr += QStringLiteral("/items");
            cur = items;
        } else if (JPtr ap = cur->member(QStringLiteral("additionalProperties")); ap && ap->type == JNode::Object) {
            ptr += QStringLiteral("/additionalProperties");
            cur = ap;
        } else {
            return {};
        }
    }
    return ptr;
}

QString SchemaModel::describe(const QString &documentPointer) const
{
    const QString sp = schemaFor(documentPointer);
    if (sp.isEmpty() && !documentPointer.isEmpty())
        return {};
    return str(deref(at(sp)), "description");
}

// ---------------------------------------------------------------------------------------------------------------
// Required members and the values the editor creates them with

JPtr SchemaModel::schemaAt(const QString &documentPointer) const
{
    if (!m_root)
        return {};
    const QString sp = schemaFor(documentPointer);
    if (sp.isEmpty() && !documentPointer.isEmpty())
        return {};
    return deref(at(sp));
}

QStringList SchemaModel::requiredMembers(const QString &documentPointer) const
{
    QStringList out;
    JPtr s = schemaAt(documentPointer);
    if (!s || str(s, "type") != QLatin1String("object"))
        return out;
    JPtr r = s->member(QStringLiteral("required"));
    if (!r || r->type != JNode::Array)
        return out;
    for (const auto &x : r->items)
        out << x->str;
    // In the order of the properties.
    if (JPtr props = s->member(QStringLiteral("properties")); props && props->type == JNode::Object) {
        QStringList ordered;
        for (const auto &m : props->members)
            if (out.contains(m.key))
                ordered << m.key;
        for (const QString &k : out)
            if (!ordered.contains(k))
                ordered << k;
        out = ordered;
    }
    return out;
}

static QString parentOf(const QString &pointer, QString *last)
{
    QStringList t = splitPointer(pointer);
    if (t.isEmpty())
        return {};
    *last = t.takeLast();
    return joinPointer(t);
}

bool SchemaModel::isRequired(const QString &documentPointer) const
{
    QString last;
    const QString parent = parentOf(documentPointer, &last);
    return !documentPointer.isEmpty() && requiredMembers(parent).contains(last);
}

bool SchemaModel::isProperty(const QString &documentPointer) const
{
    QString last;
    const QString parent = parentOf(documentPointer, &last);
    if (documentPointer.isEmpty())
        return false;
    JPtr s = schemaAt(parent);
    JPtr props = s ? s->member(QStringLiteral("properties")) : JPtr();
    return props && props->type == JNode::Object && props->member(last);
}

JPtr SchemaModel::defaultFor(const QString &documentPointer) const
{
    JPtr s = schemaAt(documentPointer);
    if (!s)
        return {};
    if (JPtr d = s->member(QStringLiteral("default")))
        return d->deepCopy();
    if (JPtr c = s->member(QStringLiteral("const")))
        return c->deepCopy();
    if (JPtr e = s->member(QStringLiteral("enum")); e && e->type == JNode::Array && !e->items.empty())
        return e->items.front()->deepCopy();
    const QString type = str(s, "type");
    if (type == QLatin1String("integer") || type == QLatin1String("number")) {
        JPtr mn = s->member(QStringLiteral("minimum"));
        return JNode::makeNumber(mn && mn->number > 0 ? mn->number : 0);
    }
    if (type == QLatin1String("boolean"))
        return JNode::makeBool(false);
    if (type == QLatin1String("string")) {
        JPtr minLength = s->member(QStringLiteral("minLength"));
        if ((minLength && minLength->number > 0) || s->member(QStringLiteral("pattern")))
            return {};
        return JNode::makeString(QString());
    }
    if (type == QLatin1String("array")) {
        JPtr minItems = s->member(QStringLiteral("minItems"));
        return minItems && minItems->number > 0 ? JPtr() : JNode::makeArray();
    }
    if (type == QLatin1String("object")) {
        JPtr o = JNode::makeObject();
        for (const QString &k : requiredMembers(documentPointer)) {
            JPtr v = defaultFor(documentPointer + QLatin1Char('/') + escapePointerToken(k));
            if (!v)
                return {};
            o->members.push_back(JMember{k, quoteString(k), -1, v});
        }
        return o;
    }
    return {};
}

} // namespace kbl
