#include "ucdnames.h"

#include <QByteArrayView>
#include <QFile>
#include <QRegularExpression>

#include <algorithm>

namespace kbl {

namespace {

bool scalar(uint v)
{
    return v <= 0x10FFFF && !(v >= 0xD800 && v <= 0xDFFF);
}

QByteArray hex(char32_t cp)
{
    return QByteArray::number(uint(cp), 16).toUpper().rightJustified(4, '0');
}

bool boundary(char c)
{
    return c == ' ' || c == '-';
}

// Where word w starts a word of name (at the start or after a space or hyphen), -1 for nowhere; *whole: it is that
// whole word (a whole-word place wins over an earlier prefix place).
qsizetype wordAt(QByteArrayView name, QByteArrayView w, bool *whole)
{
    qsizetype found = -1;
    for (qsizetype from = 0;;) {
        const qsizetype i = name.indexOf(w, from);
        if (i < 0)
            return found;
        if (i == 0 || boundary(name.at(i - 1))) {
            const qsizetype end = i + w.size();
            if (end == name.size() || boundary(name.at(end))) {
                *whole = true;
                return i;
            }
            if (found < 0) {
                found = i;
                *whole = false;
            }
        }
        from = i + 1;
    }
}

} // namespace

const UnicodeNames &UnicodeNames::bundled()
{
    static const UnicodeNames names = [] {
        QFile f(QStringLiteral(":/yakbd/unicode/names.txt"));
        return UnicodeNames(f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray());
    }();
    return names;
}

UnicodeNames::UnicodeNames(const QByteArray &text)
{
    m_named.reserve(48000);
    m_blob.reserve(text.size());
    char32_t next = 0;
    for (qsizetype pos = 0; pos < text.size();) {
        qsizetype end = text.indexOf('\n', pos);
        if (end < 0)
            end = text.size();
        const QByteArrayView line(text.constData() + pos, end - pos);
        pos = end + 1;
        if (line.isEmpty() || line.front() == '#')
            continue;
        if (line.front() == '@') {
            m_version = QString::fromLatin1(line.sliced(1));
        } else if (line.front() == '=') {
            next = line.sliced(1).toUInt(nullptr, 16);
        } else if (const qsizetype semi = line.indexOf(';'); semi > 0) {
            const QByteArrayView span = line.first(semi);
            const qsizetype dots = span.indexOf("..");
            if (dots > 0)
                m_ranges.push_back({char32_t(span.first(dots).toUInt(nullptr, 16)),
                                    char32_t(span.sliced(dots + 2).toUInt(nullptr, 16)),
                                    line.sliced(semi + 1).toByteArray()});
        } else {
            const bool mark = line.front() == '+';
            const QByteArrayView name = mark ? line.sliced(1) : line;
            m_named.push_back({next++, quint32(m_blob.size()), quint16(name.size()), mark});
            m_blob.append(name);
        }
    }
    // Hangul syllables are searchable by name too: 11 172 names, built here once.
    for (const Range &r : m_ranges) {
        if (r.prefix.endsWith('-'))
            continue;
        for (char32_t cp = r.first; cp <= r.last; ++cp) {
            const QByteArray name = hangulName(cp);
            m_named.push_back({cp, quint32(m_blob.size()), quint16(name.size()), false});
            m_blob.append(name);
        }
    }
    std::sort(m_named.begin(), m_named.end(), [](const Named &a, const Named &b) { return a.cp < b.cp; });
}

const UnicodeNames::Named *UnicodeNames::findNamed(char32_t cp) const
{
    const auto it = std::lower_bound(m_named.begin(), m_named.end(), cp,
                                     [](const Named &n, char32_t c) { return n.cp < c; });
    return it != m_named.end() && it->cp == cp ? &*it : nullptr;
}

const UnicodeNames::Range *UnicodeNames::findRange(char32_t cp) const
{
    for (const Range &r : m_ranges)
        if (cp >= r.first && cp <= r.last)
            return &r;
    return nullptr;
}

QByteArray UnicodeNames::hangulName(char32_t cp)
{
    // The Unicode Standard, section 3.12 (Hangul Syllable Name Generation): L, V and T jamo short names.
    static const char *const l[] = {"G", "GG", "N", "D", "DD", "R", "M", "B", "BB", "S",
                                    "SS", "", "J", "JJ", "C", "K", "T", "P", "H"};
    static const char *const v[] = {"A", "AE", "YA", "YAE", "EO", "E", "YEO", "YE", "O", "WA", "WAE",
                                    "OE", "YO", "U", "WEO", "WE", "WI", "YU", "EU", "YI", "I"};
    static const char *const t[] = {"", "G", "GG", "GS", "N", "NJ", "NH", "D", "L", "LG", "LM", "LB", "LS", "LT",
                                    "LP", "LH", "M", "B", "BS", "S", "SS", "NG", "J", "C", "K", "T", "P", "H"};
    const uint s = cp - 0xAC00;
    if (s >= 11172)
        return {};
    return QByteArray("HANGUL SYLLABLE ") + l[s / 588] + v[(s % 588) / 28] + t[s % 28];
}

QString UnicodeNames::name(char32_t cp) const
{
    if (const Named *n = findNamed(cp))
        return QString::fromLatin1(m_blob.constData() + n->offset, n->length);
    if (const Range *r = findRange(cp))
        return QString::fromLatin1(r->prefix.endsWith('-') ? r->prefix + hex(cp) : hangulName(cp));
    return {};
}

bool UnicodeNames::isMark(char32_t cp) const
{
    const Named *n = findNamed(cp);
    return n && n->mark;
}

QString UnicodeNames::codePointText(char32_t cp)
{
    return QStringLiteral("U+") + QString::fromLatin1(hex(cp));
}

QString UnicodeNames::glyph(char32_t cp) const
{
    const QString c = QString::fromUcs4(&cp, 1);
    return isMark(cp) ? QStringLiteral("◌") + c : c;
}

QList<char32_t> UnicodeNames::search(const QString &query, int limit, int *total) const
{
    int ignored = 0;
    int &count = total ? *total : ignored;
    count = 0;
    const QString q = query.trimmed();
    if (q.isEmpty())
        return {};

    static const QRegularExpression prefixed(QStringLiteral("^(?:[Uu]\\+|0[xX])([0-9A-Fa-f]{1,6})$"));
    if (const auto m = prefixed.match(q); m.hasMatch()) {
        const uint v = m.captured(1).toUInt(nullptr, 16);
        if (!scalar(v))
            return {};
        count = 1;
        return {char32_t(v)};
    }

    const QList<uint> ucs = q.toUcs4();
    const bool words = std::all_of(ucs.begin(), ucs.end(), [](uint c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '-';
    });
    if (!words) { // pasted text: its code points, each once
        QList<char32_t> out;
        for (uint c : ucs)
            if (!out.contains(char32_t(c)) && scalar(c))
                out.append(char32_t(c));
        count = int(out.size());
        return out.mid(0, limit);
    }

    QList<char32_t> lead, trail;
    static const QRegularExpression bareHex(QStringLiteral("^[0-9A-Fa-f]{2,6}$"));
    if (ucs.size() == 1) {
        lead.append(char32_t(ucs.front()));
    } else if (bareHex.match(q).hasMatch()) {
        const uint v = q.toUInt(nullptr, 16);
        if (scalar(v))
            (std::any_of(ucs.begin(), ucs.end(), [](uint c) { return c >= '0' && c <= '9'; }) ? lead : trail)
                .append(char32_t(v));
    }

    const QByteArray upper = q.toUpper().toLatin1();
    QList<QByteArray> qwords;
    for (const QByteArray &w : upper.split(' '))
        if (!w.isEmpty())
            qwords.append(w);
    const QByteArray joined = qwords.join(' ');

    struct Hit
    {
        int score;
        int length;
        char32_t cp;
        bool operator<(const Hit &o) const
        {
            return score != o.score ? score < o.score : length != o.length ? length < o.length : cp < o.cp;
        }
    };
    std::vector<Hit> hits;
    for (const Named &n : m_named) {
        const QByteArrayView name(m_blob.constData() + n.offset, n.length);
        int partial = 0;
        bool all = true;
        for (const QByteArray &w : qwords) {
            bool whole = false;
            if (wordAt(name, w, &whole) < 0) {
                all = false;
                break;
            }
            partial += whole ? 0 : 1;
        }
        if (all)
            hits.push_back({name == joined ? 0 : 1 + partial, int(n.length), n.cp});
    }
    // Derived ranges ("cjk unified ideograph", "egyptian hieroglyph 13000"): every query word in the prefix, or one
    // hex word naming a member.
    std::vector<Hit> rangeHits;
    for (const Range &r : m_ranges) {
        if (!r.prefix.endsWith('-'))
            continue; // Hangul: named above
        char32_t only = 0;
        bool all = true;
        for (const QByteArray &w : qwords) {
            bool whole = false;
            if (wordAt(r.prefix, w, &whole) >= 0)
                continue;
            bool ok = false;
            const uint v = w.toUInt(&ok, 16);
            if (ok && !only && v >= r.first && v <= r.last) {
                only = v;
                continue;
            }
            all = false;
            break;
        }
        if (!all)
            continue;
        if (only)
            rangeHits.push_back({1, int(r.prefix.size()) + 4, only});
        else
            for (char32_t cp = r.first; cp <= r.last; ++cp)
                rangeHits.push_back({2, int(r.prefix.size()) + 4, cp});
    }

    QList<char32_t> out = lead;
    const auto take = [&](std::vector<Hit> &list) {
        count += int(list.size());
        const size_t room = size_t(std::max<qsizetype>(0, limit - out.size()));
        const size_t n = std::min(room, list.size());
        std::partial_sort(list.begin(), list.begin() + n, list.end());
        for (size_t i = 0; i < n; ++i)
            if (!lead.contains(list[i].cp) && !trail.contains(list[i].cp))
                out.append(list[i].cp);
    };
    take(hits);
    take(rangeHits);
    count += int(lead.size() + trail.size());
    for (char32_t cp : trail)
        if (out.size() < limit)
            out.append(cp);
    return out.mid(0, limit);
}

} // namespace kbl
