// Writes resources/unicode/names.txt, the character names the editor's character picker searches, from
// UnicodeData.txt of the Unicode Character Database (https://www.unicode.org/Public/<version>/ucd/UnicodeData.txt),
// the same version and file yakbd-cli's tools/genucd reads (its internal/unicode/norm/tables.go records the SHA-256).
// C++ on Qt Core, built with the tests (no other toolchain); run it from the repository root:
//
//   build/tests/genucdnames /path/to/UnicodeData.txt 18.0.0 resources/unicode/names.txt
//
// Kept: every assigned code point with a name, with a flag for combining marks (General_Category M*). Left out:
// controls (Cc), surrogates (Cs), private use (Co); the picker reaches those only by a typed U+ code point.
// Ranges whose names are derived (UnicodeData's "<..., First>" / "<..., Last>" pairs, and runs of names that end
// in their own code point) become one line each. The file is plain text; rcc compresses it into the binary.
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QStringList>
#include <QTextStream>

#include <cstdio>
#include <vector>

namespace {

struct Entry
{
    uint first = 0, last = 0; // last > first or prefix set: a range
    QByteArray name;          // a name, or a range's prefix
    bool mark = false;
    bool range = false;
};

QByteArray hex(uint cp)
{
    return QByteArray::number(cp, 16).toUpper().rightJustified(4, '0');
}

// The name prefix of a "<Label, First>" range (UAX #44 Name derivation rules NR1/NR2; the patterns as
// extracted/DerivedName.txt of the same version writes them). An unknown label stops the generator: add it here.
bool rangePrefix(const QByteArray &label, QByteArray *prefix)
{
    if (label.startsWith("CJK Ideograph"))
        *prefix = "CJK UNIFIED IDEOGRAPH-";
    else if (label.startsWith("Tangut Ideograph"))
        *prefix = "TANGUT IDEOGRAPH-";
    else if (label == "Jurchen Character")
        *prefix = "JURCHEN CHARACTER-";
    else if (label == "Seal Character")
        *prefix = "SMALL SEAL CHARACTER-";
    else if (label == "Hangul Syllable")
        *prefix = "HANGUL SYLLABLE"; // NR1: built from the syllable's jamo
    else
        return false;
    return true;
}

int fail(const QString &message)
{
    std::fprintf(stderr, "genucdnames: %s\n", qPrintable(message));
    return 1;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() != 4)
        return fail(QStringLiteral("usage: genucdnames <UnicodeData.txt> <unicode version> <out>"));
    QFile in(args.at(1));
    if (!in.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("cannot read %1").arg(args.at(1)));
    const QByteArray data = in.readAll();
    const QByteArray sha = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();

    std::vector<Entry> entries;
    bool open = false; // inside a First/Last pair
    int lineNo = 0;
    for (const QByteArray &line : data.split('\n')) {
        ++lineNo;
        if (line.trimmed().isEmpty())
            continue;
        const QList<QByteArray> f = line.split(';');
        bool ok = false;
        const uint cp = f.value(0).toUInt(&ok, 16);
        if (f.size() < 15 || !ok || cp > 0x10FFFF)
            return fail(QStringLiteral("line %1: not a UnicodeData.txt record").arg(lineNo));
        const QByteArray name = f.at(1), gc = f.at(2);
        const bool skip = gc == "Cc" || gc == "Cs" || gc == "Co";
        if (name.startsWith('<') && name.endsWith(", Last>")) {
            if (!open)
                return fail(QStringLiteral("line %1: Last without First").arg(lineNo));
            open = false;
            if (!skip)
                entries.back().last = cp;
            continue;
        }
        if (open)
            return fail(QStringLiteral("line %1: First without Last").arg(lineNo));
        if (name.startsWith('<') && name.endsWith(", First>")) {
            open = true;
            if (skip)
                continue;
            Entry e;
            e.first = e.last = cp;
            e.range = true;
            if (!rangePrefix(name.mid(1, name.size() - 9), &e.name))
                return fail(QStringLiteral("line %1: unknown range %2").arg(lineNo).arg(QString::fromLatin1(name)));
            entries.push_back(e);
            continue;
        }
        if (skip)
            continue;
        if (name.startsWith('<'))
            return fail(QStringLiteral("line %1: unexpected label %2").arg(lineNo).arg(QString::fromLatin1(name)));
        Entry e;
        e.first = e.last = cp;
        e.name = name;
        e.mark = gc.startsWith('M');
        entries.push_back(e);
    }
    if (open)
        return fail(QStringLiteral("the file ends inside a range"));

    // Runs of at least 8 names "PREFIX-<own code point>" (CJK compatibility ideographs, Egyptian hieroglyphs,
    // Khitan, Nushu, ...) become ranges.
    std::vector<Entry> out;
    for (size_t i = 0; i < entries.size();) {
        const Entry &e = entries[i];
        const QByteArray own = "-" + hex(e.first);
        if (!e.range && !e.mark && e.name.endsWith(own)) {
            const QByteArray prefix = e.name.left(e.name.size() - own.size() + 1);
            size_t j = i + 1;
            while (j < entries.size() && !entries[j].range && !entries[j].mark
                   && entries[j].first == entries[j - 1].first + 1 && entries[j].name == prefix + hex(entries[j].first))
                ++j;
            if (j - i >= 8) {
                Entry r;
                r.first = e.first;
                r.last = entries[j - 1].first;
                r.name = prefix;
                r.range = true;
                out.push_back(r);
                i = j;
                continue;
            }
        }
        out.push_back(e);
        ++i;
    }

    QByteArray text;
    text += "# Unicode character names for the editor's character picker: UnicodeData.txt of the Unicode Character\n"
            "# Database " + args.at(2).toLatin1() + ", sha256 " + sha + ".\n"
            "# Generated by tools/genucdnames; do not edit. Unicode License v3 (third_party/licenses/Unicode-3.0.txt).\n"
            "# \"NAME\" names the next code point, \"+NAME\" a combining mark (General_Category M*), \"=XXXX\" sets the next\n"
            "# code point, \"XXXX..YYYY;PREFIX\" is a range named PREFIX + the code point in hex (PREFIX ending in \"-\") or\n"
            "# Hangul syllables named by the Unicode Standard's algorithm (section 3.12). Not listed: controls (Cc),\n"
            "# surrogates (Cs), private use (Co), unassigned code points.\n"
            "@" + args.at(2).toLatin1() + "\n";
    uint next = 0;
    for (const Entry &e : out) {
        if (e.range) {
            text += hex(e.first) + ".." + hex(e.last) + ";" + e.name + "\n";
            continue;
        }
        if (e.first != next)
            text += "=" + hex(e.first) + "\n";
        text += (e.mark ? "+" : "") + e.name + "\n";
        next = e.first + 1;
    }
    QFile o(args.at(3));
    if (!o.open(QIODevice::WriteOnly) || o.write(text) != text.size())
        return fail(QStringLiteral("cannot write %1").arg(args.at(3)));
    return 0;
}
