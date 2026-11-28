// The editor's views and edits of touch layouts (SPEC §8, §9.4, §11, §14.4): layer sets, layers, rows of KeyIds,
// the keys they name and their gestures. Format knowledge only: what a platform builds from them is the CLI's.
#include "kbldocument.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace kbl {

namespace {

QString str(const JPtr &obj, const char *name)
{
    JPtr v = obj && obj->type == JNode::Object ? obj->member(QLatin1String(name)) : JPtr();
    return v && v->type == JNode::String ? v->str : QString();
}

double num(const JPtr &obj, const char *name, double fallback)
{
    JPtr v = obj && obj->type == JNode::Object ? obj->member(QLatin1String(name)) : JPtr();
    return v && v->type == JNode::Number ? v->number : fallback;
}

bool flag(const JPtr &obj, const char *name)
{
    JPtr v = obj && obj->type == JNode::Object ? obj->member(QLatin1String(name)) : JPtr();
    return v && v->type == JNode::Bool && v->boolean;
}

QStringList strings(const JPtr &arr)
{
    QStringList out;
    if (arr && arr->type == JNode::Array)
        for (const auto &i : arr->items)
            if (i->type == JNode::String)
                out << i->str;
    return out;
}

JPtr stringArray(const QStringList &list)
{
    JPtr a = JNode::makeArray();
    for (const QString &s : list)
        a->items.push_back(JNode::makeString(s));
    return a;
}

void addMember(const JPtr &obj, const QString &key, const JPtr &value)
{
    obj->members.push_back(JMember{key, quoteString(key), -1, value});
}

// Implied keys (SPEC §8): a single letter or digit, space and gap need no definition.
bool impliedId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[0-9A-Za-z]$"));
    return id == QLatin1String("space") || id == QLatin1String("gap") || re.match(id).hasMatch();
}

JPtr impliedKey(const QString &id)
{
    JPtr k = JNode::makeObject();
    if (id == QLatin1String("gap")) {
        addMember(k, QStringLiteral("gap"), JNode::makeBool(true));
    } else if (id == QLatin1String("space")) {
        addMember(k, QStringLiteral("output"), JNode::makeString(QStringLiteral(" ")));
        addMember(k, QStringLiteral("stretch"), JNode::makeBool(true));
    } else {
        addMember(k, QStringLiteral("output"), JNode::makeString(id));
    }
    return k;
}

QString functionSymbol(const QString &f)
{
    static const QHash<QString, QString> s{
        {QStringLiteral("backspace"), QStringLiteral("⌫")}, {QStringLiteral("enter"), QStringLiteral("⏎")},
        {QStringLiteral("tab"), QStringLiteral("⇥")},       {QStringLiteral("escape"), QStringLiteral("Esc")},
        {QStringLiteral("shift"), QStringLiteral("⇧")},     {QStringLiteral("capsLock"), QStringLiteral("⇪")},
        {QStringLiteral("space"), QStringLiteral("␣")},     {QStringLiteral("nextKeyboard"), QStringLiteral("🌐")},
    };
    return s.value(f, f);
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// Views

QVariantList KblDocument::touchSets() const
{
    QVariantList out;
    JPtr sets = node(QStringLiteral("/touch"));
    if (!sets || sets->type != JNode::Array)
        return out;
    for (size_t i = 0; i < sets->items.size(); ++i) {
        const JPtr &s = sets->items[i];
        QVariantMap m;
        const double width = num(s, "minDeviceWidth", -1);
        // SPEC §9.4: a set without deviceClass is a tablet from 90 mm on, otherwise a phone (shown as derived).
        const QString cls = str(s, "deviceClass");
        const QString shownClass = !cls.isEmpty() ? cls : width >= 90 ? QStringLiteral("tablet") : QStringLiteral("phone");
        m[QStringLiteral("index")] = int(i);
        m[QStringLiteral("deviceClass")] = cls;
        m[QStringLiteral("shownClass")] = shownClass;
        m[QStringLiteral("orientation")] = str(s, "orientation");
        m[QStringLiteral("minDeviceWidth")] = width < 0 ? QVariant() : QVariant(int(width));
        m[QStringLiteral("systemRow")] = flag(s, "systemRow");
        JPtr ls = s->type == JNode::Object ? s->member(QStringLiteral("layers")) : JPtr();
        m[QStringLiteral("layerCount")] = ls ? ls->childCount() : 0;
        QStringList parts{shownClass == QLatin1String("tablet") ? tr("Tablet") : tr("Phone")};
        const QString o = str(s, "orientation");
        if (o == QLatin1String("portrait"))
            parts << tr("portrait");
        else if (o == QLatin1String("landscape"))
            parts << tr("landscape");
        if (width >= 0)
            parts << tr("from %1 mm").arg(int(width));
        m[QStringLiteral("label")] = parts.join(QStringLiteral(" · "));
        out << m;
    }
    return out;
}

QVariantList KblDocument::touchLayers(int set) const
{
    QVariantList out;
    JPtr ls = node(QStringLiteral("/touch/%1/layers").arg(set));
    if (!ls || ls->type != JNode::Array)
        return out;
    for (size_t i = 0; i < ls->items.size(); ++i) {
        const JPtr &l = ls->items[i];
        QVariantMap m;
        m[QStringLiteral("index")] = int(i);
        m[QStringLiteral("id")] = str(l, "id");
        m[QStringLiteral("returnLayerId")] = str(l, "returnLayerId");
        JPtr rows = l->type == JNode::Object ? l->member(QStringLiteral("rows")) : JPtr();
        m[QStringLiteral("rowCount")] = rows ? rows->childCount() : 0;
        m[QStringLiteral("label")] = str(l, "id").isEmpty() ? QStringLiteral("?") : str(l, "id");
        out << m;
    }
    return out;
}

JPtr KblDocument::touchKeyNode(const QString &id) const
{
    if (JPtr k = node(QStringLiteral("/keys/") + escapePointerToken(id)); k && k->type == JNode::Object)
        return k;
    return impliedId(id) ? impliedKey(id) : JPtr();
}

// The key cap text (SPEC §14.4 step 2): the key's display (§12), else its output or dead key, else the symbol of
// its function, else the layer it switches to.
QString KblDocument::touchLabel(const QString &id, const JPtr &k, QString *kind) const
{
    *kind = QStringLiteral("text");
    if (!k) {
        *kind = QStringLiteral("missing");
        return id;
    }
    if (flag(k, "gap")) {
        *kind = QStringLiteral("gap");
        return {};
    }
    JPtr out = k->member(QStringLiteral("output"));
    const QString outText = out && out->type == JNode::String ? out->str : QString();
    if (JPtr entries = node(QStringLiteral("/displays/entries")); entries && entries->type == JNode::Array) {
        for (const auto &e : entries->items)
            if (str(e, "keyId") == id && !str(e, "display").isEmpty())
                return displayText(str(e, "display"));
        if (!outText.isEmpty())
            for (const auto &e : entries->items)
                if (str(e, "output") == outText && !str(e, "display").isEmpty())
                    return displayText(str(e, "display"));
    }
    if (const QString dk = str(k, "deadKey"); !dk.isEmpty()) {
        *kind = QStringLiteral("deadKey");
        JPtr d = node(QStringLiteral("/deadKeys/") + escapePointerToken(dk));
        const QString disp = str(d, "display");
        return displayText(!disp.isEmpty() ? disp : !str(d, "spacing").isEmpty() ? str(d, "spacing") : dk);
    }
    if (out && out->type == JNode::Array) {
        QString t;
        for (const auto &part : out->items)
            if (part->type == JNode::String)
                t += part->str;
        return displayText(t) + QStringLiteral("•");
    }
    const QString fn = str(k, "function");
    if (!outText.trimmed().isEmpty() || (!outText.isEmpty() && fn.isEmpty()))
        return displayText(outText);
    if (!fn.isEmpty()) {
        *kind = QStringLiteral("function");
        return functionSymbol(fn);
    }
    if (const QString l = str(k, "layerId"); !l.isEmpty()) {
        *kind = QStringLiteral("layer");
        return l;
    }
    return id;
}

QVariantMap KblDocument::touchLayout(int set, int layer) const
{
    QVariantMap out;
    const QString lp = QStringLiteral("/touch/%1/layers/%2").arg(set).arg(layer);
    JPtr rows = node(lp + QStringLiteral("/rows"));
    if (!rows || rows->type != JNode::Array)
        return out;
    JPtr heights = node(lp + QStringLiteral("/rowHeights"));
    // SPEC §9.4: the widest row fills the keyboard; in a shorter row the room left goes to its stretch keys in
    // proportion to their widths, or is split equally before and after the row. Rows share the height in
    // proportion to rowHeights (default 1 each).
    struct Cell {
        QString id;
        JPtr key;
        double w;
    };
    std::vector<std::vector<Cell>> cells;
    double units = 0;
    for (const auto &r : rows->items) {
        std::vector<Cell> row;
        double total = 0;
        for (const QString &id : strings(r)) {
            JPtr k = touchKeyNode(id);
            const double w = num(k, "width", 1);
            row.push_back(Cell{id, k, w});
            total += w;
        }
        units = std::max(units, total);
        cells.push_back(row);
    }
    units = std::max(units, 1.0);
    QVariantList outRows;
    double y = 0;
    for (size_t r = 0; r < cells.size(); ++r) {
        double total = 0, stretchW = 0;
        for (const Cell &c : cells[r]) {
            total += c.w;
            if (flag(c.key, "stretch"))
                stretchW += c.w;
        }
        const double room = units - total;
        double x = stretchW > 0 ? 0 : room / 2;
        QVariantList keys;
        for (size_t i = 0; i < cells[r].size(); ++i) {
            const Cell &c = cells[r][i];
            const double w = c.w + (stretchW > 0 && flag(c.key, "stretch") ? room * c.w / stretchW : 0);
            QString kind;
            QVariantMap k;
            k[QStringLiteral("index")] = int(i);
            k[QStringLiteral("id")] = c.id;
            k[QStringLiteral("x")] = x;
            k[QStringLiteral("w")] = w;
            QString label = touchLabel(c.id, c.key, &kind);
            if (!renderable(label)) // an emoji or a script without a font: the code points, or the function's name
                label = kind != QLatin1String("function") ? codePoints(label)
                        : str(c.key, "function") == QLatin1String("nextKeyboard") ? tr("Next") : str(c.key, "function");
            k[QStringLiteral("label")] = label;
            k[QStringLiteral("kind")] = kind;
            k[QStringLiteral("hint")] = str(c.key, "hint");
            k[QStringLiteral("function")] = str(c.key, "function");
            k[QStringLiteral("layerId")] = str(c.key, "layerId");
            k[QStringLiteral("longPress")] = int(strings(c.key ? c.key->member(QStringLiteral("longPressKeyIds")) : JPtr()).size());
            k[QStringLiteral("multiTap")] = int(strings(c.key ? c.key->member(QStringLiteral("multiTapKeyIds")) : JPtr()).size());
            k[QStringLiteral("flick")] = !str(c.key, "flickId").isEmpty();
            k[QStringLiteral("defined")] = exists(QStringLiteral("/keys/") + escapePointerToken(c.id));
            keys << k;
            x += w;
        }
        const double h = heights && heights->type == JNode::Array && r < heights->items.size()
                                  && heights->items[r]->type == JNode::Number
                              ? heights->items[r]->number
                              : 1;
        QVariantMap row;
        row[QStringLiteral("index")] = int(r);
        row[QStringLiteral("y")] = y;
        row[QStringLiteral("height")] = h;
        row[QStringLiteral("keys")] = keys;
        outRows << row;
        y += h;
    }
    out[QStringLiteral("units")] = units;
    out[QStringLiteral("heightUnits")] = std::max(y, 1.0);
    out[QStringLiteral("rows")] = outRows;
    out[QStringLiteral("rowHeights")] = bool(heights);
    return out;
}

int KblDocument::touchUses(const QString &id) const
{
    int n = 0;
    if (JPtr sets = node(QStringLiteral("/touch")); sets && sets->type == JNode::Array)
        for (const auto &s : sets->items)
            if (JPtr ls = s->type == JNode::Object ? s->member(QStringLiteral("layers")) : JPtr(); ls && ls->type == JNode::Array)
                for (const auto &l : ls->items)
                    if (JPtr rows = l->type == JNode::Object ? l->member(QStringLiteral("rows")) : JPtr(); rows && rows->type == JNode::Array)
                        for (const auto &r : rows->items)
                            n += int(strings(r).count(id));
    return n;
}

QVariantMap KblDocument::touchKey(const QString &id) const
{
    QVariantMap m;
    m[QStringLiteral("id")] = id;
    const QString ptr = QStringLiteral("/keys/") + escapePointerToken(id);
    m[QStringLiteral("pointer")] = ptr;
    const bool defined = exists(ptr);
    JPtr k = touchKeyNode(id);
    m[QStringLiteral("defined")] = defined;
    m[QStringLiteral("implied")] = !defined && bool(k);
    m[QStringLiteral("exists")] = bool(k);
    m[QStringLiteral("uses")] = touchUses(id);
    QString kind;
    m[QStringLiteral("label")] = touchLabel(id, k, &kind);
    m[QStringLiteral("kind")] = kind;
    JPtr out = k ? k->member(QStringLiteral("output")) : JPtr();
    m[QStringLiteral("output")] = out && out->type == JNode::String ? out->str : QString();
    m[QStringLiteral("outputEditable")] = !out || out->type == JNode::String;
    m[QStringLiteral("deadKey")] = str(k, "deadKey");
    m[QStringLiteral("gap")] = flag(k, "gap");
    m[QStringLiteral("width")] = num(k, "width", 1);
    m[QStringLiteral("hasWidth")] = k && bool(k->member(QStringLiteral("width")));
    m[QStringLiteral("stretch")] = flag(k, "stretch");
    m[QStringLiteral("layerId")] = str(k, "layerId");
    m[QStringLiteral("function")] = str(k, "function");
    m[QStringLiteral("hint")] = str(k, "hint");
    m[QStringLiteral("flickId")] = str(k, "flickId");
    m[QStringLiteral("longPress")] = strings(k ? k->member(QStringLiteral("longPressKeyIds")) : JPtr());
    m[QStringLiteral("longPressDefault")] = str(k, "longPressDefaultKeyId");
    m[QStringLiteral("multiTap")] = strings(k ? k->member(QStringLiteral("multiTapKeyIds")) : JPtr());
    return m;
}

QStringList KblDocument::touchKeyIds() const
{
    QStringList out = keysAt(QStringLiteral("/keys"));
    QSet<QString> seen(out.begin(), out.end());
    QStringList used;
    if (JPtr sets = node(QStringLiteral("/touch")); sets && sets->type == JNode::Array)
        for (const auto &s : sets->items)
            if (JPtr ls = s->type == JNode::Object ? s->member(QStringLiteral("layers")) : JPtr(); ls && ls->type == JNode::Array)
                for (const auto &l : ls->items)
                    if (JPtr rows = l->type == JNode::Object ? l->member(QStringLiteral("rows")) : JPtr(); rows && rows->type == JNode::Array)
                        for (const auto &r : rows->items)
                            for (const QString &id : strings(r))
                                if (!seen.contains(id)) {
                                    seen.insert(id);
                                    used << id;
                                }
    std::sort(used.begin(), used.end());
    return out + used;
}

QVariantList KblDocument::flickSegments(const QString &id) const
{
    QVariantList out;
    const QString f = str(touchKeyNode(id), "flickId");
    JPtr segs = f.isEmpty() ? JPtr() : node(QStringLiteral("/flicks/%1/segments").arg(escapePointerToken(f)));
    if (segs && segs->type == JNode::Array)
        for (const auto &s : segs->items) {
            QVariantMap m;
            m[QStringLiteral("directions")] = strings(s->type == JNode::Object ? s->member(QStringLiteral("directions")) : JPtr()).join(QLatin1Char(' '));
            m[QStringLiteral("keyId")] = str(s, "keyId");
            out << m;
        }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Edits of keys. A key the layout only implies (a letter, space, gap) gets its definition written with the first
// change, in the same undo step.

bool KblDocument::keyEdits(const QString &id, const std::function<void(const JPtr &)> &change, std::vector<Edit> &edits) const
{
    const QString ptr = QStringLiteral("/keys/") + escapePointerToken(id);
    JPtr cur = node(ptr);
    JPtr base = cur && cur->type == JNode::Object ? cur : impliedId(id) ? impliedKey(id) : JNode::makeObject();
    JPtr next = base->deepCopy();
    change(next);
    if (cur && sameValue(*cur, *next))
        return false;
    if (cur && cur->type == JNode::Object) {
        // Member by member, so that the members not changed keep their text.
        for (const auto &m : cur->members)
            if (!next->member(m.key)) {
                Edit e;
                if (planRemove(ptr + QLatin1Char('/') + escapePointerToken(m.key), &e))
                    edits.push_back(e);
            }
        for (const auto &m : next->members) {
            JPtr old = cur->member(m.key);
            if (old && sameValue(*old, *m.value) && old->type == m.value->type)
                continue;
            Edit e;
            if (planSet(ptr + QLatin1Char('/') + escapePointerToken(m.key), m.value, &e))
                edits.push_back(e);
        }
        return true;
    }
    Edit e;
    if (!planSet(ptr, next, &e))
        return false;
    edits.push_back(e);
    return true;
}

bool KblDocument::changeKey(const QString &id, const std::function<void(const JPtr &)> &change, const QString &label)
{
    if (!loaded() || id.isEmpty())
        return false;
    std::vector<Edit> edits;
    if (!keyEdits(id, change, edits) || edits.empty())
        return false;
    return applyEdits(edits, label);
}

static void setMember(const JPtr &obj, const QString &key, const JPtr &value)
{
    const int at = obj->indexOf(key);
    if (!value) {
        if (at >= 0)
            obj->members.erase(obj->members.begin() + at);
    } else if (at >= 0) {
        obj->members[size_t(at)].value = value;
    } else {
        obj->members.push_back(JMember{key, quoteString(key), -1, value});
    }
}

void KblDocument::setTouchKeyValue(const QString &id, const QString &member, const QVariant &value)
{
    static const QSet<QString> allowed{QStringLiteral("output"), QStringLiteral("deadKey"), QStringLiteral("gap"),
                                       QStringLiteral("width"), QStringLiteral("stretch"), QStringLiteral("layerId"),
                                       QStringLiteral("function"), QStringLiteral("hint"), QStringLiteral("longPressDefaultKeyId")};
    if (!allowed.contains(member))
        return;
    JPtr v;
    if (value.typeId() == QMetaType::Bool)
        v = value.toBool() ? JNode::makeBool(true) : JPtr(); // gap and stretch are `true` or absent
    else if (value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Int)
        v = JNode::makeNumber(value.toDouble());
    else if (value.isValid() && !value.toString().isEmpty())
        v = JNode::makeString(value.toString());
    // An output emits nothing when it is empty: keep "" as an explicit value only when the user typed it into a
    // key that has no other content; otherwise an empty field removes the output.
    changeKey(id, [&](const JPtr &k) {
        setMember(k, member, v);
        if (v && member == QLatin1String("output"))
            setMember(k, QStringLiteral("deadKey"), {});
        if (v && member == QLatin1String("deadKey"))
            setMember(k, QStringLiteral("output"), {});
        if (v && member == QLatin1String("gap"))
            for (const char *m : {"output", "deadKey", "layerId", "function", "flickId", "longPressKeyIds",
                                  "longPressDefaultKeyId", "multiTapKeyIds", "stretch", "hint"})
                setMember(k, QLatin1String(m), {});
    }, tr("Edit key %1").arg(id));
}

void KblDocument::setTouchKeyList(const QString &id, const QString &member, const QStringList &ids)
{
    if (member != QLatin1String("longPressKeyIds") && member != QLatin1String("multiTapKeyIds"))
        return;
    std::vector<Edit> edits;
    for (const QString &c : ids)
        defineCharacterKey(c, edits);
    keyEdits(id, [&](const JPtr &k) {
        setMember(k, member, ids.isEmpty() ? JPtr() : stringArray(ids));
        if (member == QLatin1String("longPressKeyIds") && !ids.contains(str(k, "longPressDefaultKeyId")))
            setMember(k, QStringLiteral("longPressDefaultKeyId"), {});
    }, edits);
    rollBackPlanned(edits);
    applyEdits(edits, member == QLatin1String("longPressKeyIds") ? tr("Long press of %1").arg(id) : tr("Multi-tap of %1").arg(id));
}

void KblDocument::setFlickSegments(const QString &id, const QVariantList &segments)
{
    JPtr segs = JNode::makeArray();
    for (const QVariant &v : segments) {
        const QVariantMap m = v.toMap();
        const QStringList dirs = m.value(QStringLiteral("directions")).toString().split(QRegularExpression(QStringLiteral("[\\s,]+")), Qt::SkipEmptyParts);
        const QString key = m.value(QStringLiteral("keyId")).toString();
        if (dirs.isEmpty() || key.isEmpty())
            continue;
        JPtr s = JNode::makeObject();
        addMember(s, QStringLiteral("directions"), stringArray(dirs));
        addMember(s, QStringLiteral("keyId"), JNode::makeString(key));
        segs->items.push_back(s);
    }
    JPtr k = touchKeyNode(id);
    QString flick = str(k, "flickId");
    std::vector<Edit> edits;
    Edit e;
    if (segs->items.empty()) {
        if (flick.isEmpty())
            return;
        // The key loses its flicks; the flick itself goes when no other key uses it.
        int users = 0;
        if (JPtr keys = node(QStringLiteral("/keys")); keys && keys->type == JNode::Object)
            for (const auto &m : keys->members)
                if (str(m.value, "flickId") == flick)
                    ++users;
        keyEdits(id, [&](const JPtr &kk) { setMember(kk, QStringLiteral("flickId"), {}); }, edits);
        applyPlanned(edits);
        if (users <= 1 && planRemove(QStringLiteral("/flicks/") + escapePointerToken(flick), &e))
            edits.push_back(e);
        rollBackPlanned(edits);
        applyEdits(edits, tr("Remove flicks of %1").arg(id));
        return;
    }
    if (flick.isEmpty()) {
        flick = id;
        for (int n = 2; exists(QStringLiteral("/flicks/") + escapePointerToken(flick)); ++n)
            flick = id + QString::number(n);
        keyEdits(id, [&](const JPtr &kk) { setMember(kk, QStringLiteral("flickId"), JNode::makeString(flick)); }, edits);
        applyPlanned(edits);
        JPtr f = JNode::makeObject();
        addMember(f, QStringLiteral("segments"), segs);
        if (planSet(QStringLiteral("/flicks/") + escapePointerToken(flick), f, &e))
            edits.push_back(e);
    } else if (planSet(QStringLiteral("/flicks/%1/segments").arg(escapePointerToken(flick)), segs, &e)) {
        JPtr old = node(QStringLiteral("/flicks/%1/segments").arg(escapePointerToken(flick)));
        if (old && sameValue(*old, *segs))
            return;
        edits.push_back(e);
    }
    rollBackPlanned(edits);
    applyEdits(edits, tr("Flicks of %1").arg(id));
}

void KblDocument::applyPlanned(std::vector<Edit> &edits)
{
    for (Edit &e : edits)
        if (!e.applied) {
            apply(e, true);
            e.applied = true;
        }
}

void KblDocument::rollBackPlanned(std::vector<Edit> &edits)
{
    for (auto it = edits.rbegin(); it != edits.rend(); ++it)
        if (it->applied) {
            apply(*it, false);
            it->applied = false;
        }
}

// ---------------------------------------------------------------------------------------------------------------
// Edits of rows. rowHeights, when the layer has it, keeps one entry per row in the same undo step (SPEC §19).

static QString layerPtr(int set, int layer)
{
    return QStringLiteral("/touch/%1/layers/%2").arg(set).arg(layer);
}

static Edit arrayInsert(const QString &parent, int index, const JPtr &value)
{
    Edit e;
    e.parent = parent;
    e.index = index;
    e.after = value;
    return e;
}

// A key id that is one character and names no key is defined as the key that types it (an id like "å" types å), so
// that a list or row can be given characters. The definition is planned (and applied) into edits.
void KblDocument::defineCharacterKey(const QString &id, std::vector<Edit> &edits)
{
    if (id.toUcs4().size() != 1 || touchKeyNode(id))
        return;
    JPtr k = JNode::makeObject();
    addMember(k, QStringLiteral("output"), JNode::makeString(id));
    Edit e;
    if (planSet(QStringLiteral("/keys/") + escapePointerToken(id), k, &e)) {
        edits.push_back(e);
        applyPlanned(edits); // later edits are planned on top of this one
    }
}

void KblDocument::placeTouchKey(int set, int layer, int row, int index, const QString &id)
{
    const QString p = layerPtr(set, layer) + QStringLiteral("/rows/%1/%2").arg(row).arg(index);
    JPtr cur = node(p);
    if (!cur || id.isEmpty() || id.contains(QRegularExpression(QStringLiteral("[\\s,]"))) || cur->str == id)
        return;
    std::vector<Edit> edits;
    defineCharacterKey(id, edits);
    Edit e;
    if (planSet(p, JNode::makeString(id), &e))
        edits.push_back(e);
    rollBackPlanned(edits);
    applyEdits(edits, tr("Place %1").arg(id));
}

void KblDocument::insertTouchKey(int set, int layer, int row, int index, const QString &id)
{
    const QString r = layerPtr(set, layer) + QStringLiteral("/rows/%1").arg(row);
    JPtr arr = node(r);
    if (!arr || arr->type != JNode::Array || id.isEmpty() || id.contains(QRegularExpression(QStringLiteral("[\\s,]"))))
        return;
    std::vector<Edit> edits;
    defineCharacterKey(id, edits);
    edits.push_back(arrayInsert(r, std::clamp(index, 0, int(arr->items.size())), JNode::makeString(id)));
    rollBackPlanned(edits);
    applyEdits(edits, tr("Add key %1").arg(id));
}

void KblDocument::removeTouchKey(int set, int layer, int row, int index)
{
    const QString p = layerPtr(set, layer) + QStringLiteral("/rows/%1/%2").arg(row).arg(index);
    JPtr cur = node(p);
    if (cur)
        removeAt(p, tr("Remove key %1").arg(cur->str));
}

bool KblDocument::moveTouchKey(int set, int layer, int row, int index, int toRow, int toIndex)
{
    const QString rows = layerPtr(set, layer) + QStringLiteral("/rows");
    JPtr from = node(rows + QStringLiteral("/%1").arg(row));
    JPtr to = node(rows + QStringLiteral("/%1").arg(toRow));
    if (!from || !to || from->type != JNode::Array || to->type != JNode::Array || index < 0 || index >= int(from->items.size()))
        return false;
    const int limit = int(to->items.size()) - (row == toRow ? 1 : 0);
    toIndex = std::clamp(toIndex, 0, limit);
    if (row == toRow && toIndex == index)
        return false;
    Edit out;
    if (!planRemove(rows + QStringLiteral("/%1/%2").arg(row).arg(index), &out))
        return false;
    std::vector<Edit> edits{out, arrayInsert(rows + QStringLiteral("/%1").arg(toRow), toIndex, out.before)};
    return applyEdits(edits, tr("Move key %1").arg(out.before->str));
}

void KblDocument::insertTouchRow(int set, int layer, int index)
{
    const QString lp = layerPtr(set, layer);
    JPtr rows = node(lp + QStringLiteral("/rows"));
    if (!rows || rows->type != JNode::Array)
        return;
    index = std::clamp(index, 0, int(rows->items.size()));
    // A new row holds one gap key, so that it can be selected and its first key placed.
    std::vector<Edit> edits{arrayInsert(lp + QStringLiteral("/rows"), index, stringArray({QStringLiteral("gap")}))};
    if (JPtr h = node(lp + QStringLiteral("/rowHeights")); h && h->type == JNode::Array)
        edits.push_back(arrayInsert(lp + QStringLiteral("/rowHeights"), std::min(index, int(h->items.size())), JNode::makeNumber(1)));
    applyEdits(edits, tr("Add row"));
}

void KblDocument::removeTouchRow(int set, int layer, int row)
{
    const QString lp = layerPtr(set, layer);
    JPtr rows = node(lp + QStringLiteral("/rows"));
    if (!rows || rows->type != JNode::Array || rows->items.size() < 2 || row < 0 || row >= int(rows->items.size()))
        return; // a layer has at least one row
    std::vector<Edit> edits;
    Edit e;
    if (planRemove(lp + QStringLiteral("/rows/%1").arg(row), &e))
        edits.push_back(e);
    if (JPtr h = node(lp + QStringLiteral("/rowHeights")); h && h->type == JNode::Array && row < int(h->items.size())
                                                          && planRemove(lp + QStringLiteral("/rowHeights/%1").arg(row), &e))
        edits.push_back(e);
    applyEdits(edits, tr("Remove row"));
}

void KblDocument::moveTouchRow(int set, int layer, int row, int to)
{
    const QString lp = layerPtr(set, layer);
    JPtr rows = node(lp + QStringLiteral("/rows"));
    if (!rows || rows->type != JNode::Array || row < 0 || row >= int(rows->items.size()))
        return;
    to = std::clamp(to, 0, int(rows->items.size()) - 1);
    if (to == row)
        return;
    std::vector<Edit> edits;
    for (const QString &arr : {QStringLiteral("/rows"), QStringLiteral("/rowHeights")}) {
        JPtr a = node(lp + arr);
        if (!a || a->type != JNode::Array || row >= int(a->items.size()) || to >= int(a->items.size()))
            continue;
        Edit out;
        planRemove(lp + arr + QStringLiteral("/%1").arg(row), &out);
        edits.push_back(out);
        edits.push_back(arrayInsert(lp + arr, to, out.before));
    }
    applyEdits(edits, tr("Move row"));
}

void KblDocument::setTouchRowHeight(int set, int layer, int row, double height)
{
    const QString lp = layerPtr(set, layer);
    JPtr rows = node(lp + QStringLiteral("/rows"));
    if (!rows || rows->type != JNode::Array || row < 0 || row >= int(rows->items.size()) || !(height >= 0.01 && height <= 100))
        return;
    JPtr h = node(lp + QStringLiteral("/rowHeights"));
    if (h && h->type == JNode::Array && int(h->items.size()) == int(rows->items.size())) {
        setNode(lp + QStringLiteral("/rowHeights/%1").arg(row), JNode::makeNumber(height), tr("Row height"));
        return;
    }
    // No (or a mismatched) rowHeights: write one entry per row, every other row keeping height 1.
    JPtr a = JNode::makeArray();
    for (int i = 0; i < int(rows->items.size()); ++i) {
        const bool keep = h && h->type == JNode::Array && i < int(h->items.size()) && h->items[size_t(i)]->type == JNode::Number;
        a->items.push_back(JNode::makeNumber(i == row ? height : keep ? h->items[size_t(i)]->number : 1));
    }
    setNode(lp + QStringLiteral("/rowHeights"), a, tr("Row height"));
}

// ---------------------------------------------------------------------------------------------------------------
// Sets and layers

static JPtr letterRows()
{
    JPtr rows = JNode::makeArray();
    for (const char *r : {"qwertyuiop", "asdfghjkl", "zxcvbnm"}) {
        QStringList ids;
        for (const QChar c : QLatin1String(r))
            ids << QString(c);
        rows->items.push_back(stringArray(ids));
    }
    return rows;
}

void KblDocument::addTouchSet()
{
    if (!loaded())
        return;
    JPtr layer = JNode::makeObject();
    addMember(layer, QStringLiteral("id"), JNode::makeString(QStringLiteral("base")));
    addMember(layer, QStringLiteral("rows"), letterRows());
    JPtr layers = JNode::makeArray();
    layers->items.push_back(layer);
    JPtr set = JNode::makeObject();
    addMember(set, QStringLiteral("layers"), layers);
    JPtr sets = node(QStringLiteral("/touch"));
    if (sets && sets->type == JNode::Array) {
        std::vector<Edit> edits{arrayInsert(QStringLiteral("/touch"), int(sets->items.size()), set)};
        applyEdits(edits, tr("Add touch layer set"));
    } else {
        JPtr arr = JNode::makeArray();
        arr->items.push_back(set);
        setNode(QStringLiteral("/touch"), arr, tr("Add touch layer set"));
    }
}

QString KblDocument::addTouchLayer(int set, const QString &id)
{
    JPtr ls = node(QStringLiteral("/touch/%1/layers").arg(set));
    if (!ls || ls->type != JNode::Array)
        return tr("No such layer set");
    if (id.isEmpty() || id.contains(QRegularExpression(QStringLiteral("[\\s,]"))))
        return tr("A layer id is a single word without commas");
    for (const auto &l : ls->items)
        if (str(l, "id") == id)
            return tr("The set has a layer “%1” already").arg(id);
    JPtr layer = JNode::makeObject();
    addMember(layer, QStringLiteral("id"), JNode::makeString(id));
    addMember(layer, QStringLiteral("rows"), letterRows());
    std::vector<Edit> edits{arrayInsert(QStringLiteral("/touch/%1/layers").arg(set), int(ls->items.size()), layer)};
    applyEdits(edits, tr("Add layer %1").arg(id));
    return {};
}

} // namespace kbl
