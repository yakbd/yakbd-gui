#include "jsontext.h"

#include <QRegularExpression>
#include <algorithm>
#include <functional>
#include <vector>

namespace kbl::jsontext {

// ---------------------------------------------------------------------------------------------------------------
// Addresses

namespace {

bool isSep(QChar c)
{
    return c == QLatin1Char('/') || c == QLatin1Char('.');
}

bool isIndex(const QString &t, int size, int *out)
{
    if (t.isEmpty() || (t.size() > 1 && t[0] == QLatin1Char('0')))
        return false;
    for (QChar c : t)
        if (!c.isDigit())
            return false;
    bool ok = false;
    const int v = t.toInt(&ok);
    if (!ok || v >= size)
        return false;
    *out = v;
    return true;
}

QString decode(QString t)
{
    t.replace(QLatin1String("~1"), QLatin1String("/"));
    t.replace(QLatin1String("~0"), QLatin1String("~"));
    return t;
}

struct Resolution {
    QStringList tokens; // the existing part
    qsizetype consumed = -1;
    bool complete = false;
};

void walk(const JPtr &node, const QString &s, qsizetype pos, QStringList &tokens, Resolution &best)
{
    if (pos > best.consumed) {
        best.tokens = tokens;
        best.consumed = pos;
    }
    if (pos >= s.size()) {
        best.complete = true;
        return;
    }
    if (!node)
        return;
    const QStringView rest = QStringView(s).mid(pos);
    if (node->type == JNode::Object) {
        struct Candidate {
            qsizetype len;
            QString key;
        };
        std::vector<Candidate> cands;
        for (const JMember &m : node->members) {
            const QString forms[2] = {m.key, escapePointerToken(m.key)};
            for (int f = 0; f < 2; ++f) {
                const QString &form = forms[f];
                if (f == 1 && form == forms[0])
                    break;
                if (form.isEmpty() || !rest.startsWith(form))
                    continue;
                if (rest.size() == form.size() || isSep(rest[form.size()]))
                    cands.push_back({form.size(), m.key});
            }
        }
        std::stable_sort(cands.begin(), cands.end(), [](const Candidate &a, const Candidate &b) { return a.len > b.len; });
        for (const Candidate &c : cands) {
            tokens << c.key;
            const qsizetype next = pos + c.len + (pos + c.len < s.size() ? 1 : 0);
            walk(node->member(c.key), s, next, tokens, best);
            tokens.removeLast();
            if (best.complete)
                return;
        }
    } else if (node->type == JNode::Array) {
        qsizetype end = pos;
        while (end < s.size() && !isSep(s[end]))
            ++end;
        int i = 0;
        if (isIndex(s.mid(pos, end - pos), int(node->items.size()), &i)) {
            tokens << QString::number(i);
            walk(node->items[size_t(i)], s, end < s.size() ? end + 1 : end, tokens, best);
            tokens.removeLast();
        }
    }
}

} // namespace

QString addressToPointer(const JPtr &root, const QString &address)
{
    const QString s = address.trimmed();
    if (s.isEmpty() || s == QLatin1String("/") || s == QLatin1String("."))
        return {};
    if (s.startsWith(QLatin1Char('/')))
        return s;
    QString body = s;
    while (!body.isEmpty() && isSep(body.back()))
        body.chop(1);
    QStringList tokens;
    Resolution best;
    walk(root, body, 0, tokens, best);
    QStringList out = best.tokens;
    if (!best.complete) {
        const QString rest = body.mid(best.consumed);
        static const QRegularExpression seps(QStringLiteral("[./]"));
        for (const QString &t : rest.split(seps))
            out << decode(t);
    }
    return joinPointer(out);
}

QString pointerToAddress(const JPtr &root, const QString &pointer)
{
    if (pointer.isEmpty() || pointer == QLatin1String("/"))
        return {};
    bool ok = false;
    const QStringList tokens = splitPointer(pointer, &ok);
    if (!ok)
        return pointer;
    for (const QString &t : tokens)
        if (t.isEmpty() || t.contains(QLatin1Char('.')) || t.contains(QLatin1Char('/')) || t.contains(QLatin1Char('~'))
            || t != t.trimmed())
            return pointer;
    const QString dotted = tokens.join(QLatin1Char('.'));
    return addressToPointer(root, dotted) == pointer ? dotted : pointer;
}

// ---------------------------------------------------------------------------------------------------------------
// Indentation

QString stripIndent(const QString &text)
{
    QString t = text;
    t.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    t.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    t.replace(QChar(QChar::ParagraphSeparator), QLatin1Char('\n'));
    t.replace(QChar(QChar::LineSeparator), QLatin1Char('\n'));
    QString out;
    out.reserve(t.size());
    bool lineStart = true;
    for (QChar c : t) {
        if (lineStart && (c == QLatin1Char(' ') || c == QLatin1Char('\t')))
            continue;
        lineStart = c == QLatin1Char('\n');
        out += c;
    }
    return out;
}

QList<int> lineDepths(const QStringList &lines)
{
    QList<int> out;
    out.reserve(lines.size());
    int depth = 0;
    for (const QString &line : lines) {
        qsizetype first = 0;
        while (first < line.size() && line[first].isSpace())
            ++first;
        const bool closes = first < line.size() && (line[first] == QLatin1Char('}') || line[first] == QLatin1Char(']'));
        out << qMax(0, depth - (closes ? 1 : 0));
        bool inString = false;
        for (qsizetype i = 0; i < line.size(); ++i) {
            const QChar c = line[i];
            if (inString) {
                if (c == QLatin1Char('\\'))
                    ++i;
                else if (c == QLatin1Char('"'))
                    inString = false;
            } else if (c == QLatin1Char('"')) {
                inString = true;
            } else if (c == QLatin1Char('{') || c == QLatin1Char('[')) {
                ++depth;
            } else if (c == QLatin1Char('}') || c == QLatin1Char(']')) {
                depth = qMax(0, depth - 1);
            }
        }
    }
    return out;
}

QString indent(const QString &stripped)
{
    const QStringList lines = stripped.split(QLatin1Char('\n'));
    const QList<int> depths = lineDepths(lines);
    QString out;
    out.reserve(stripped.size() + stripped.size() / 2);
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (i)
            out += QLatin1Char('\n');
        if (!lines[i].isEmpty())
            out += QString(depths[i] * indentWidth, QLatin1Char(' '));
        out += lines[i];
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Enter

int commaOnEnter(const QString &t, int pos)
{
    if (pos < 0 || pos > t.size())
        return -1;
    // Mid-line Enter: no comma.
    for (qsizetype i = pos; i < t.size() && t[i] != QLatin1Char('\n'); ++i)
        if (!t[i].isSpace())
            return -1;

    enum Phase { Key, Colon, Value, After };
    struct Level {
        bool object;
        Phase phase;
    };
    std::vector<Level> stack;
    bool lastIsValue = false;
    qsizetype lastEnd = -1;
    auto value = [&](qsizetype end) {
        lastIsValue = false;
        if (stack.empty())
            return; // the root value: nothing follows it
        Level &top = stack.back();
        if (top.phase == Value) {
            top.phase = After;
            lastIsValue = true;
            lastEnd = end;
        }
    };
    static const QRegularExpression number(QStringLiteral("^-?(0|[1-9][0-9]*)(\\.[0-9]+)?([eE][+-]?[0-9]+)?$"));
    qsizetype i = 0;
    while (i < pos) {
        const QChar c = t[i];
        if (c == QLatin1Char('"')) {
            qsizetype j = i + 1;
            while (j < pos && t[j] != QLatin1Char('"') && t[j] != QLatin1Char('\n'))
                j += t[j] == QLatin1Char('\\') ? 2 : 1;
            if (j >= pos)
                return -1; // pos is inside a string
            if (t[j] == QLatin1Char('\n')) { // an unclosed string ends with its line
                lastIsValue = false;
                i = j;
                continue;
            }
            if (!stack.empty() && stack.back().object && stack.back().phase == Key) {
                stack.back().phase = Colon;
                lastIsValue = false;
            } else {
                value(j + 1);
            }
            i = j + 1;
        } else if (c == QLatin1Char('{') || c == QLatin1Char('[')) {
            const bool object = c == QLatin1Char('{');
            stack.push_back({object, object ? Key : Value});
            lastIsValue = false;
            ++i;
        } else if (c == QLatin1Char('}') || c == QLatin1Char(']')) {
            if (!stack.empty())
                stack.pop_back();
            value(i + 1);
            ++i;
        } else if (c == QLatin1Char(':')) {
            if (!stack.empty() && stack.back().object && stack.back().phase == Colon)
                stack.back().phase = Value;
            lastIsValue = false;
            ++i;
        } else if (c == QLatin1Char(',')) {
            if (!stack.empty())
                stack.back().phase = stack.back().object ? Key : Value;
            lastIsValue = false;
            ++i;
        } else if (c.isSpace()) {
            ++i;
        } else if (c.isLetterOrNumber() || c == QLatin1Char('-') || c == QLatin1Char('+') || c == QLatin1Char('.')) {
            qsizetype j = i;
            while (j < pos && (t[j].isLetterOrNumber() || t[j] == QLatin1Char('-') || t[j] == QLatin1Char('+')
                               || t[j] == QLatin1Char('.')))
                ++j;
            const QString word = t.mid(i, j - i);
            if (word == QLatin1String("true") || word == QLatin1String("false") || word == QLatin1String("null")
                || number.match(word).hasMatch())
                value(j);
            else
                lastIsValue = false;
            i = j;
        } else {
            lastIsValue = false;
            ++i;
        }
    }
    if (!lastIsValue)
        return -1;
    // The value ends the line Enter is pressed on (not an empty line below it).
    const qsizetype lineStart = t.lastIndexOf(QLatin1Char('\n'), pos - 1) + 1;
    if (lastEnd <= lineStart)
        return -1;
    qsizetype k = pos;
    while (k < t.size() && t[k].isSpace())
        ++k;
    if (k >= t.size() || t[k] == QLatin1Char(',') || t[k] == QLatin1Char('}') || t[k] == QLatin1Char(']'))
        return -1;
    return int(lastEnd);
}

// ---------------------------------------------------------------------------------------------------------------
// Pending changes

bool Changes::isEmpty() const
{
    if (!removed.isEmpty())
        return false;
    return std::all_of(marks.begin(), marks.end(), [](Mark m) { return m == Same; });
}

namespace {

// Text with its UTF-8 bytes and where each line starts (byte offsets).
struct Text {
    QByteArray utf8;
    QStringList lines;
    std::vector<qsizetype> starts;

    explicit Text(const QString &s) : utf8(s.toUtf8()), lines(s.split(QLatin1Char('\n')))
    {
        starts.push_back(0);
        for (qsizetype i = 0; i < utf8.size(); ++i)
            if (utf8[i] == '\n')
                starts.push_back(i + 1);
    }
    int lineOf(qsizetype offset) const
    {
        return int(std::upper_bound(starts.begin(), starts.end(), offset) - starts.begin()) - 1;
    }
    // Only white space before begin on its line, and only white space or one comma after end on its line.
    bool wholeLines(qsizetype begin, qsizetype end) const
    {
        for (qsizetype i = starts[size_t(lineOf(begin))]; i < begin; ++i)
            if (utf8[i] != ' ' && utf8[i] != '\t')
                return false;
        bool comma = false;
        for (qsizetype i = end; i < utf8.size() && utf8[i] != '\n'; ++i) {
            if (utf8[i] == ',' && !comma)
                comma = true;
            else if (utf8[i] != ' ' && utf8[i] != '\t' && utf8[i] != '\r')
                return false;
        }
        return true;
    }
};

struct Differ {
    const Text &o, &e;
    Changes &out;

    void mark(int line, Changes::Mark m)
    {
        if (line >= 0 && line < out.marks.size() && out.marks[line] < m)
            out.marks[line] = m;
    }
    void added(qsizetype begin, qsizetype end)
    {
        const Changes::Mark m = e.wholeLines(begin, end) ? Changes::Added : Changes::Changed;
        for (int l = e.lineOf(begin); l <= e.lineOf(end - 1); ++l)
            mark(l, m);
    }
    void removed(qsizetype begin, qsizetype end, int anchor, int containerLine)
    {
        if (!o.wholeLines(begin, end)) {
            mark(containerLine, Changed);
            return;
        }
        QStringList &ghosts = out.removed[anchor];
        for (int l = o.lineOf(begin); l <= o.lineOf(end - 1); ++l)
            ghosts << o.lines.value(l);
    }
    static constexpr Changes::Mark Changed = Changes::Changed;

    void changed(const JNode &was, const JNode &now)
    {
        const int first = e.lineOf(now.begin), last = e.lineOf(now.end - 1);
        for (int l = first; l <= last; ++l)
            mark(l, Changed);
        if (!was.isContainer() && !now.isContainer())
            out.was.insert(first, QString::fromUtf8(was.raw));
        else
            out.was.insert(first, QString::fromUtf8(serializeValue(*was.deepCopy(), {}, true)));
    }

    void diff(const JNode &a, const JNode &b)
    {
        if (sameValue(a, b))
            return;
        if (a.type == JNode::Object && b.type == JNode::Object)
            objects(a, b);
        else if (a.type == JNode::Array && b.type == JNode::Array)
            arrays(a, b);
        else
            changed(a, b);
    }

    void objects(const JNode &a, const JNode &b)
    {
        const int closeLine = e.lineOf(b.end - 1), openLine = e.lineOf(b.begin);
        for (const JMember &m : b.members) {
            if (JPtr was = a.member(m.key))
                diff(*was, *m.value);
            else
                added(m.keyBegin, m.value->end);
        }
        for (size_t i = 0; i < a.members.size(); ++i) {
            const JMember &m = a.members[i];
            if (b.member(m.key))
                continue;
            int anchor = closeLine;
            for (size_t j = i + 1; j < a.members.size(); ++j) {
                const int k = b.indexOf(a.members[j].key);
                if (k >= 0) {
                    anchor = e.lineOf(b.members[size_t(k)].keyBegin);
                    break;
                }
            }
            removed(m.keyBegin, m.value->end, anchor, openLine);
        }
    }

    void arrays(const JNode &a, const JNode &b)
    {
        const auto &x = a.items;
        const auto &y = b.items;
        const int closeLine = e.lineOf(b.end - 1), openLine = e.lineOf(b.begin);
        size_t pre = 0;
        while (pre < x.size() && pre < y.size() && sameValue(*x[pre], *y[pre]))
            ++pre;
        size_t suf = 0;
        while (suf < x.size() - pre && suf < y.size() - pre && sameValue(*x[x.size() - 1 - suf], *y[y.size() - 1 - suf]))
            ++suf;
        const size_t n = x.size() - pre - suf, m = y.size() - pre - suf;
        // Longest common subsequence of equal elements in the middle (positional when it would be large).
        std::vector<std::pair<size_t, size_t>> pairs; // matched (i, j), middle-relative
        if (n && m && n * m <= 40000) {
            std::vector<std::vector<int>> L(n + 1, std::vector<int>(m + 1, 0));
            for (size_t i = n; i-- > 0;)
                for (size_t j = m; j-- > 0;)
                    L[i][j] = sameValue(*x[pre + i], *y[pre + j]) ? L[i + 1][j + 1] + 1 : std::max(L[i + 1][j], L[i][j + 1]);
            size_t i = 0, j = 0;
            while (i < n && j < m) {
                if (sameValue(*x[pre + i], *y[pre + j])) {
                    pairs.push_back({i, j});
                    ++i, ++j;
                } else if (L[i + 1][j] >= L[i][j + 1]) {
                    ++i;
                } else {
                    ++j;
                }
            }
        }
        pairs.push_back({n, m}); // sentinel: the end of the middle
        size_t i = 0, j = 0;
        for (const auto &[pi, pj] : pairs) {
            // The gap before this match: pair up by position, the rest is added or removed.
            const size_t ga = pi - i, gb = pj - j, both = std::min(ga, gb);
            for (size_t k = 0; k < both; ++k)
                diff(*x[pre + i + k], *y[pre + j + k]);
            for (size_t k = both; k < gb; ++k)
                added(y[pre + j + k]->begin, y[pre + j + k]->end);
            const size_t nextB = pre + pj; // the element of b after the gap
            const int anchor = nextB < y.size() ? e.lineOf(y[nextB]->begin) : closeLine;
            for (size_t k = both; k < ga; ++k)
                removed(x[pre + i + k]->begin, x[pre + i + k]->end, anchor, openLine);
            i = pi + 1, j = pj + 1;
        }
    }
};

QString trimmedLine(const QString &s)
{
    return s.trimmed();
}

void lineDiff(const Text &o, const Text &e, Changes &out)
{
    const QStringList &a = o.lines, &b = e.lines;
    const qsizetype na = a.size(), nb = b.size();
    qsizetype pre = 0;
    while (pre < na && pre < nb && trimmedLine(a[pre]) == trimmedLine(b[pre]))
        ++pre;
    qsizetype suf = 0;
    while (suf < na - pre && suf < nb - pre && trimmedLine(a[na - 1 - suf]) == trimmedLine(b[nb - 1 - suf]))
        ++suf;
    const qsizetype n = na - pre - suf, m = nb - pre - suf;
    std::vector<std::pair<qsizetype, qsizetype>> pairs;
    if (n && m && n * m <= 1000000) {
        std::vector<std::vector<int>> L(size_t(n + 1), std::vector<int>(size_t(m + 1), 0));
        for (qsizetype i = n; i-- > 0;)
            for (qsizetype j = m; j-- > 0;)
                L[size_t(i)][size_t(j)] = trimmedLine(a[pre + i]) == trimmedLine(b[pre + j])
                                              ? L[size_t(i + 1)][size_t(j + 1)] + 1
                                              : std::max(L[size_t(i + 1)][size_t(j)], L[size_t(i)][size_t(j + 1)]);
        qsizetype i = 0, j = 0;
        while (i < n && j < m) {
            if (trimmedLine(a[pre + i]) == trimmedLine(b[pre + j])) {
                pairs.push_back({i, j});
                ++i, ++j;
            } else if (L[size_t(i + 1)][size_t(j)] >= L[size_t(i)][size_t(j + 1)]) {
                ++i;
            } else {
                ++j;
            }
        }
    }
    pairs.push_back({n, m});
    qsizetype i = 0, j = 0;
    for (const auto &[pi, pj] : pairs) {
        for (qsizetype k = j; k < pj; ++k)
            if (!b[pre + k].trimmed().isEmpty())
                out.marks[pre + k] = Changes::Added;
        if (pi > i) {
            QStringList &ghosts = out.removed[int(pre + pj)];
            for (qsizetype k = i; k < pi; ++k)
                ghosts << a[pre + k];
        }
        i = pi + 1, j = pj + 1;
    }
}

} // namespace

Changes changes(const QString &original, const QString &edited)
{
    Changes out;
    const Text o(original), e(edited);
    out.marks = QList<Changes::Mark>(e.lines.size(), Changes::Same);
    if (original.trimmed().isEmpty()) { // nothing there yet: every line is new
        for (qsizetype l = 0; l < e.lines.size(); ++l)
            if (!e.lines[l].trimmed().isEmpty())
                out.marks[l] = Changes::Added;
        return out;
    }
    ParseError oe, ee;
    const JDocument od = parseDocument(o.utf8, &oe);
    const JDocument ed = edited.trimmed().isEmpty() ? JDocument{} : parseDocument(e.utf8, &ee);
    if (od.root && ed.root && oe.ok() && ee.ok()) {
        out.byValue = true;
        Differ d{o, e, out};
        d.diff(*od.root, *ed.root);
    } else {
        lineDiff(o, e, out);
    }
    // An empty removal list is no removal.
    for (auto it = out.removed.begin(); it != out.removed.end();)
        it = it->isEmpty() ? out.removed.erase(it) : std::next(it);
    return out;
}

} // namespace kbl::jsontext
