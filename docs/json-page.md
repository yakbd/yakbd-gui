# The JSON page

The **JSON** page shows any part of a `.kbl.json` file as JSON text and replaces it with what you type. It covers
what the other pages do not. Their **Edit as JSON** links, and Problems entries that point at a place no
other page shows, open it at that part.

## Address

Type where the part is in **Address** and press Enter or **Show**:

- a dotted address: `hardware.layers.0`, `targets.windows.strings`;
- a JSON Pointer, with or without the leading `/`: `/hardware/layers/0`, `hardware/layers/0`;
- nothing (or `/`) for the whole file, which the page shows but does not edit.

`~1` stands for `/` and `~0` for `~`, as in a JSON Pointer. A name that itself contains `.` or `/` is found when it
exists in the file (the existing name wins). After the last part that exists, every `.` and `/` separates. To name a
new member whose name contains `.` or `/`, write a JSON Pointer that starts with `/` (`/a.b`, `/a~1b`): that form is
taken exactly as written.

After **Show** the field shows the dotted address, or the JSON Pointer when a part is empty or contains `.`, `/` or
`~`. When nothing is at the address yet, the page says so and **Apply** creates it.

## Editing

- **Indentation** comes from the nesting: each line is drawn indented by how many brackets are open before it, and
  follows as you type. It is not text: it cannot be selected or typed into, the cursor does not stop in it, and Home
  goes to the line's first character. **Copy** gives the JSON indented by two spaces per level, and **Paste** drops the
  pasted lines' leading spaces and tabs.
- **Enter** at the end of a member or array element that has no comma (after a string value, a number, `true`,
  `false`, `null`, `}` or `]`) adds the comma before the new line, when something other than a closing bracket
  follows. It adds none inside a string, after `{`, `[` or `:`, after a property name, in the middle of a line, on an
  empty line, before `}` or `]`, or where a comma already follows. Enter and its comma are one undo step.
- **Apply** replaces the part as one undo step of the document. An error (with its line and column, counted in the
  indented text) shows beside the buttons. **Revert** goes back to the document's text, and **Remove** removes the part.

## Pending changes

Until **Apply** or **Revert**, the editor shows how its text differs from the document:

| Change | Shown as | Gutter |
| --- | --- | --- |
| Added member, element or line | green line | `+` |
| Changed value | yellow line; the old value struck through after it | `~` |
| Removed member, element or line | red, struck-through line where it was (not part of the text, never copied) | `−` |

When the text is valid JSON it is compared by value: members by name, array elements in order (an element inserted
or removed in the middle marks only that element), white space and member order ignored. While it is not valid
JSON, the lines are compared instead. After an undo of the document the marks follow the restored value. With a
high-contrast theme the lines are not tinted; the gutter marks and the strikethrough remain.
