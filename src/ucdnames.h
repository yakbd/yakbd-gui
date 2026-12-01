// Unicode character names for the character picker: the bundled resources/unicode/names.txt (generated from the
// UCD's UnicodeData.txt by tools/genucdnames; its header names the version and the file's SHA-256) and the search
// over them. No widgets; loaded on first use.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <vector>

namespace kbl {

class UnicodeNames
{
public:
    // The bundled names (:/yakbd/unicode/names.txt), read once.
    static const UnicodeNames &bundled();
    // Names from the text of a names.txt (tests).
    explicit UnicodeNames(const QByteArray &text);

    QString version() const { return m_version; }
    // The character's name ("LATIN SMALL LETTER A"), empty for a code point without one here (controls,
    // private use, unassigned).
    QString name(char32_t cp) const;
    // A combining mark (General_Category M*): shown on a dotted circle.
    bool isMark(char32_t cp) const;
    // How many named code points and derived ranges the data holds.
    int namedCount() const { return int(m_named.size()); }
    int rangeCount() const { return int(m_ranges.size()); }

    // The code points a query finds, best first, at most limit; *total = all it finds. A query is
    // - a code point: "U+0060", "0x60" (only that one; any scalar value, also controls and unassigned ones);
    // - pasted text with anything but letters, digits, spaces and hyphens ("é", "`", "→"): its code points;
    // - name words ("tilde", "vulgar fraction one sixth"): names with a word starting with each query word;
    //   exact names first, then whole words, then shorter names. A single character also finds itself first,
    //   and bare hex ("60", "e9") the code point (first when it has a digit, else last).
    QList<char32_t> search(const QString &query, int limit, int *total = nullptr) const;

    // "U+0060" (4 to 6 hex digits).
    static QString codePointText(char32_t cp);
    // What to show for the character: a combining mark on U+25CC DOTTED CIRCLE.
    QString glyph(char32_t cp) const;

private:
    struct Named
    {
        char32_t cp;
        quint32 offset;
        quint16 length;
        bool mark;
    };
    struct Range
    {
        char32_t first, last;
        QByteArray prefix; // ends in '-': prefix + hex; else Hangul syllables
    };
    const Named *findNamed(char32_t cp) const;
    const Range *findRange(char32_t cp) const;
    static QByteArray hangulName(char32_t cp);

    QString m_version;
    QByteArray m_blob; // the names, one after the other
    std::vector<Named> m_named;
    std::vector<Range> m_ranges;
};

} // namespace kbl
