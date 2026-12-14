# The Touch Layout page

On-screen keyboards (Android on-screen, iOS, and Keyman's touch layouts) are built from a layout's **touch layer
sets** (the kbl specification, §8, §9.4 and §11). The **Touch Layout** page shows and edits them. The `yakbd` tool
decides what a platform makes of them, and the page holds no platform rules.

## What the page shows

- **Set**: one tab per touch layer set, named by its device class, orientation and minimum width ("Phone",
  "Tablet · from 100 mm"). Below the tabs: the set's **device class** (phone or tablet; without one, the class the
  specification derives from the width), its **orientation** (both, portrait or landscape), the **minimum width** in
  millimetres from which a device uses it, and **Target adds the bottom row** (`systemRow`: the rows leave out the
  next-keyboard, layer-switch, space and enter keys, and each target adds its own bottom row, drawn as a placeholder).
  **Preview landscape** draws a set that names no orientation with landscape proportions.
- **Layers** (the second row of tabs): one tab per layer of the set, and **After a key, back to**: the layer a one-shot
  layer returns to (`returnLayerId`, such as a shift layer that returns to `base` after one letter).
- The **keyboard**: the layer's rows as the specification lays them out. Widths are key units. The widest row fills
  the keyboard, a shorter row gives its room to its stretching keys or is centred, and rows share the height by
  their row heights. A key shows its display text, output or dead key, the symbol of its special-key kind, or the
  layer it switches to. Its hint is drawn small in the corner, and marks show long press (…), multi-tap (×), flicks
  (↗) and a layer switch (→).

## Editing

Select a key with the mouse or the arrow keys. Enter moves to the key panel. Every change is one undo step.

- **At row, place**: which key id sits here (a list of the layout's keys, or type one), move it left or right or to
  the row above or below, add a key after it, remove it.
- **What the key does**: output, dead key, special key (Backspace, Enter, Tab, Escape, Shift, Caps Lock, Space,
  Next keyboard), the layer it switches to, hint, width, stretch, gap. A key's definition is shared by every place
  that names its id: the panel says how many places use it. A key the layout only implies (a letter or digit,
  `space`, `gap`) gets its definition written with the first change.
  The button after the Output label opens the character picker (see below).
- **Long press**: the choices in order, the default choice (the radio button), move, remove, and add by key id or
  character. Here and in a row, a single character that names no key is defined as the key that types it.
  **Multi-tap**: the same, without a default. ✎ opens a listed key.
- **Flicks**: a path of directions and the key it types.
- **Row**: its height (relative to the other rows), add a row above or below, move or remove it.
- **Set…** and **Layer…** add or remove sets and layers.

The character picker is a small window of its own beside the editor (the button with the symbols icon after the label of a
key's Text, Code points or Output field, a dead key's character fields). Search by Unicode name words (`tilde`,
`vulgar fraction one sixth`), by code point (`U+0060`, `0x60`, `60`) or paste a character; combining marks show on
a dotted circle. Enter, a double click or Insert adds the character to the field that had the focus last, for the
key selected at that moment: a Code points field gets ` U+XXXX`, a text field the character. Each insert is one
undo step. Recent picks come first. Esc closes it, and it opens again where it was left. The names are those of
the Unicode Character Database 18.0.0, the version yakbd uses. Controls, private-use and unassigned code points
are found only by typing their code point.

A layout without touch sets offers **Derive from Hardware** (also Layout › Derive Touch Layout from Hardware): the
`yakbd` tool's own rule for on-screen targets (its `pin` of the Android on-screen target) builds the layout from the
hardware layers without modifiers and with Shift, and the editor adds only that layout and its keys to the file.
**New Touch Layout** starts a set with a base layer of letters.
