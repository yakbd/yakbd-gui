// The JSON page's text rules, without widgets: addresses (JSON Pointers with or without the leading "/", dotted
// addresses), indentation by nesting depth (presentation, not characters), the comma that Enter adds, and the
// pending changes between the document's value and the edited text.
#pragma once

#include "jsontree.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace kbl::jsontext {

// An address as a person types it, as a JSON Pointer ("" = the whole file):
// - starting with "/": a JSON Pointer (RFC 6901), taken as it is; "/" alone is the whole file;
// - otherwise "/" and "." both separate the parts (hardware/layers/0, hardware.layers.0), "~1" and "~0" stand for
//   "/" and "~". Resolved against root: where a member's name contains "." or "/", the existing member wins (the
//   longest name that leads furthest). Past the last existing part every "." and "/" separates.
// White space around the address is ignored; "." alone is the whole file too.
QString addressToPointer(const JPtr &root, const QString &address);
// The form the field shows: dotted (hardware.layers.0), or the JSON Pointer when a part is empty or contains ".",
// "/" or "~", or when the dotted form would lead elsewhere in root. "" for the whole file.
QString pointerToAddress(const JPtr &root, const QString &pointer);

// Indentation: the editor holds every line without its leading white space and shows it indented by depth.
constexpr int indentWidth = 2; // spaces per level, as the document's canonical style
QString stripIndent(const QString &text);  // CR LF and CR become LF; each line's leading spaces and tabs go
// Depth of each line: the brackets opened before it and not closed (outside strings), one less when the line starts
// with a closing bracket; never below 0. Tolerant of text that does not parse (a string ends with its line).
QList<int> lineDepths(const QStringList &lines);
QString indent(const QString &stripped);   // the lines again with indentWidth spaces per depth

// Enter at pos in text (stripped lines, LF): where a comma goes first, or -1 for none. A comma goes after the value
// that ends the line before pos when that value is a complete member value or array element without a comma
// (a string that is not a key, a number, true, false, null, } or ]), the rest of the line after pos is blank, pos
// is not inside a string, and the next character after pos (on any later line) is neither ",", "}", "]" nor the end.
int commaOnEnter(const QString &text, int pos);

// The pending changes of edited (stripped lines) against original (the value's text), line by line of edited.
struct Changes {
    enum Mark { Same, Added, Changed };
    QList<Mark> marks;              // one per line of edited
    QHash<int, QString> was;        // Changed lines: the old value, compact (when one value changed)
    QMap<int, QStringList> removed; // before line N (N = the line count: after the last), the removed lines as the
                                    // original wrote them (with their indentation)
    bool byValue = false;           // true: compared by member/element; false: a line diff (the text does not parse)
    bool isEmpty() const;
};
Changes changes(const QString &original, const QString &edited);

} // namespace kbl::jsontext
