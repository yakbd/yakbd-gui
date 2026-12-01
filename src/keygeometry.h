// Where the Keyboard page draws each position: a full-size PC keyboard in key units (1u grid, cells without gaps;
// the view insets the caps). Presentation only: the format knows rows of positions (SPEC §6.2), not geometry.
#pragma once

#include <QList>
#include <QRectF>
#include <QStringList>

namespace kbl {

struct PlacedKey {
    QString id;
    QRectF rect;  // the key's cell; for a two-row Enter its wider part
    QRectF rect2; // a two-row Enter's narrower part, spanning both rows (it overlaps rect); empty otherwise
    QRectF bounds() const { return rect2.isEmpty() ? rect : rect.united(rect2); }
};

// formRows: the main block (the form's rows, frame keys excluded); formId: the form's id (us, iso, abnt2, jis, ks or
// the file's own); known: the positions the file has, in file order. Rows top to bottom, keys left to right (a key
// belongs to the row its top is in). Always drawn: the function row (Escape, F1-F12) and the main block with its frame
// keys. Drawn when the file has any of their keys: F13-F24 (a row above F1-F12), the volume keys (Mute, Down, Up in
// that row, above PrintScreen, ScrollLock, Pause), the navigation block (PrintScreen, ScrollLock, Pause,
// Insert-PageDown, the arrows) and the number pad; with everything, these always, NumpadEqual, and the form's own
// extra keys (JIS conversion keys, the ABNT2 number pad's comma). The number pad's other keys the file has (=, (, ),
// Backspace in their places, then others) take the four places on the line above it. Anything else the file has
// follows below the keyboard in groups half a key apart (media, browser, launch, system, international, number pad,
// other names, scan-code names by value), each in a fixed order.
QList<QList<PlacedKey>> placeHardwareKeys(const QList<QStringList> &formRows, const QString &formId,
                                          const QStringList &known, bool everything = false);

} // namespace kbl
