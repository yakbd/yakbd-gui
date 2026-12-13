# Targets: building for Windows, macOS, Linux, Android, iOS, ChromeOS, Keyman, QMK and Kanata

A **target** is a platform the editor checks and builds a layout for. The editor makes none of the build decisions
itself: it runs the [`yakbd`](https://github.com/yakbd/yakbd-cli) tool with `-target` and shows what the tool reports.
One layout file is one keyboard on each target.

| target (Layout › Target) | `-target` | what Build makes |
|---|---|---|
| Windows | `windows` | layout DLLs, and an installer (`.exe`) |
| macOS | `macos` | a `.keylayout` file in a layout bundle, and a zip to hand out |
| Linux (XKB) | `xkb` | XKB symbols and Compose files for Wayland and X11, and an archive with an install script |
| Android (physical) | `android` | a folder with a key character map (`.kcm`) for physical keyboards, its resources and the manifest `<receiver>` to paste, for your own Android app |
| Android (on-screen) | `androidime` | a folder with the Kotlin sources of an on-screen keyboard (input method service) and the manifest `<service>` to paste, for your own Android app |
| iOS | `ios` | a folder with the sources of one keyboard extension (Swift, `layout.json`, `Info.plist`), to add to your own app |
| ChromeOS | `chromeos` | an input-method extension folder, and its zip |
| Keyman | `keyman` | a Keyman package folder: its sources, and the `.kmp` when Keyman's `kmc` is installed; the archive is the `.kmp` alone (needs `kmc`) |
| QMK | `qmk` | the `keymap.json` of a programmable keyboard that runs QMK firmware (one file; building and flashing the firmware are done with QMK's own tools) |
| Kanata | `kanata` | a Kanata configuration file (`.kbd`, one file) |

## Picking the target

The target is picked in two places, which always agree:

- **Layout › Target**.
- The list beside **Validate** in the Problems panel.

The editor remembers the pick. It offers only the targets the `yakbd` tool next to it can build, which it asks once
with `yakbd targets -json`.

## What follows the target

- **Validate** (F7, and shortly after every change): `yakbd validate -target <target>`.
- **Layout › Pin … Defaults**: `yakbd pin -target <target>`; the values the tool chose are added to the file, as one
  undo step. Greyed out for a target without `pin`.
- **Layout › Build …** (Ctrl+B): into a folder (or, for a target whose build is one file, into the file you name).
- **Layout › Build … Archive** (Ctrl+Shift+B): one file (Windows: Build Installer). Greyed out for a target without an
  installer (Android, iOS: their builds are sources for your own app).
- The form page of the target: **Windows Target** (with the taskbar icon, below), **macOS Target**, **Linux Target**, **Android Target** (both
  Android targets), **iOS Target**, **ChromeOS, Keyman**, **QMK, Kanata** (with the fills, below).

The **Problems panel** shows the report of the last check or build: problems, the target's losses (`windows.*`,
`macos.*`, `xkb.*`, `android.*`, `androidime.*`, `ios.*`, `chromeos.*`, `keyman.*`, `qmk.*`, `kanata.*` and the general ones) and every
choice taken from a default rule (`windowsDefault.*`, `androidimeDefault.*`, ...). Entries that point into the file
open the field they concern (a touch key opens the Touch Layout page). After the target changes, the panel says
"changed since the last check" until the new check is done. **Problems** lists what needs attention (errors and
warnings, and the editor's own notes); information from the tool is under **All**. After a conversion (opening a
`.dll`, `.klc`, CLDR, `keymap.json`, `.dof` or akl.gg `.jsonc` file) the conversion's own entries (what it dropped, changed or noticed) stay in the lists,
with **import** in the **From** column, through the checks that follow, until the file is saved or another one is
opened. Long messages wrap; each cell's tooltip has its whole text. The panel's height is kept when you drag it.

Fields for which the specification lists known values (for Windows: `registration.langId`, `keyboardType.type`)
are lists you can also type into: each item shows the value and what it means ("0438 — Faroese (Faroe Islands)"),
typing part of a name or a value finds it, and the meaning of the value in the field shows under it. A valid value
that is not in the list is kept and marked "not in the list of known values". After opening a Windows layout DLL
that names no language, the Problems panel shows a note that leads to `registration.langId`; the language is
optional, since an installer built without it uses the keyboard language that is active when it runs (the tool's
rule). Every check of a Windows layout without it shows the warning `windows.langIdMissing` at that field (yakbd
0.10.1 or later; 0.6 to 0.9 showed the warning `installer.supplies`, 0.10.0 an error): a bare DLL needs the language,
and an installer takes it when it is installed. It replaces the note unless the note names the languages this
computer files the DLL under. When it names several of them, selecting the note shows **Fix: Pick the Language
from the Layout**: it opens the DLL again with `yakbd convert -langid auto` (yakbd 0.9.0 or later), which takes the
language and values of the registry entry whose Layout Text is a plain layout name (the tool's rule,
[dll-import.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/dll-import.md)); the conversion's report says
which entry it took, or why it took none. When the converted file was edited, the editor first asks to save or
discard the edits; a check that is running ends first. The note offers it once per opened DLL. Build Installer
works without a language; Layout › Build Layout DLLs fails without it.
`"windows.langIdMissing": "error"` in `targets.windows.onLoss.kinds` makes the check fail without a language.

What each build writes, whether it is one file or a folder, and the file type in the Save dialog come from the tool
(`yakbd targets -json`).

## QMK and Kanata

The **QMK, Kanata** page holds `targets.qmk`, `targets.kanata` and `targets.hostLayout` (format 0.8). A programmable
keyboard sends key presses, not characters: each character of the layout is sent as the press that types it under
the **host layout**, the layout selected on the computer the keyboard is plugged into. `targets.hostLayout` is that
table; `targets.qmk` holds the board (its QMK keyboard name, layout macro and keys). What every member means is in
yakbd's [qmk.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/qmk.md),
[kanata.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/kanata.md) and the spec's `targets/qmk.md` and
`targets/kanata.md`.

**Fill from files**, at the top of the page, fills these members from files you pick. The editor reads neither file:
it runs `yakbd pin` (yakbd 0.11.0 or later) and takes back only what it filled, as one undo step.

- **Board › Fill from info.json…** takes the board's QMK `info.json` (or `keyboard.json`): `targets.qmk.layout`,
  `keys` (each key's position, by yakbd's rule `positions`, and its matrix place) and the USB ids in `via`
  (`vendorId`, `productId`), and adds the positions the board has and the file lacks. **Layout macro** names the
  board's `LAYOUT_<name>` (needed when the board has several; the tool's message names them) and **QMK keyboard
  name** sets `targets.qmk.keyboard` (the board's folder under `keyboards/`, not in an `info.json`); both show the
  file's values until you type into them, and the fill passes them as `-board-layout` and `-keyboard`. The choices `pin` takes from default rules (keycodes, `keymap`,
  `layers`, ...) stay out of the file; **Layout › Pin QMK Defaults** writes them.
- **Host layout › Fill from a layout file…** takes the host's layout file (`.klc`, `.dll`, `.keylayout`, a
  `.kbl.json` or an XKB symbols file) into `targets.hostLayout`.

What a fill writes replaces what the file has. A file of an earlier format becomes 0.8 in the same undo step
("`kbl`" and a "`$schema`" that names the earlier schema); before that, the page shows only the fills. With **QMK**
as the target, **Layout › Build QMK Layout…** writes the `keymap.json`; with **Kanata**, the `.kbd` file.

**File › Export** writes the layout in another format with `yakbd convert -to <format>` (yakbd 0.11.0 or later):
**VIA Layout** (`.layout.json`) and **Vial Layout** (`.vil`), both from `targets.qmk` (they need `via`'s ids and
each key's matrix place), **dof Layout** (`.dof`) and **akl.gg Layout** (`.jsonc`), whose choices are on the
**Other Targets** page (`targets.dof`, `targets.akl`). The export's report shows in the Problems panel with
**export** in the **From** column.

**File › Open** converts a QMK `keymap.json` (named `keymap.json` or `<name>.keymap.json`), a `.dof` file and an
akl.gg `.jsonc` file into a new layout. A `keymap.json` needs its board: the editor asks for the board's `info.json`
(or a `.kbl.json` whose `targets.qmk` and host table the import takes), then, for an `info.json`, for the host's
layout file; yakbd takes the keymap's own `layout` as the board's layout macro (yakbd 0.11.0 or later). Only layer 0 of a keymap is read
(yakbd's [qmk.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/qmk.md) "Import";
[dof-akl.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/dof-akl.md) for the other two).

The **Keyboard** page's key panel shows a position's **Finger** (`positions.<id>.finger`, `LP` left pinky to `RP`
right pinky) for a 0.8 file, or a position that has one; `.dof` and akl.gg files carry fingers.

## Taskbar icon (Windows)

The **Windows Target** page has a **Taskbar icon** section, below the generated fields. Windows shows a layout's icon
in a small square instead of the language's abbreviation ("ENG") in the taskbar's input indicator and the
Windows key + Space list, for the user who installs the layout, after they sign out and in. Microsoft does not
document this: it is best effort (the spec:
[`targets/windows.md` §2.2](https://github.com/yakbd/kbl-spec/blob/main/targets/windows.md#22-indicator-icon-05),
[`targets/windows-install.md` §7.2](https://github.com/yakbd/kbl-spec/blob/main/targets/windows-install.md#72-indicator-icon-indicatoricon-05)).

- **Choose…** opens a file dialog for `.png` and `.ico` files only; dropping one such file onto the section does the
  same. Any other file is refused with one line. The editor converts nothing itself: it runs
  `yakbd icon <file> -json` (yakbd 0.8.0 or later). A PNG becomes an `.ico` with the frames 16 to 80 px; an `.ico`
  is checked and kept byte for byte. The result goes into `targets.windows.indicatorIcon.ico` (base64) as one undo
  step. On an error nothing changes and the section shows the tool's message.
- The tool's warnings (an image that is not square and was centred on a transparent square, one smaller than 80 px
  and upscaled, an `.ico` that lacks sizes) show in the section and in the Problems panel, with **icon** in the
  **From** column, while the file holds that icon (undo takes them away, redo brings them back).
- The preview shows the icon as Windows draws it at 100, 125, 150 and 200 % display scaling (16, 20, 24 and 32 px),
  each on a light and a dark taskbar, from the frame Windows takes at that scaling (about twice the drawn size,
  scaled down smoothly).
- **Placement**: **In the layout DLL** (the default; written as no `placement` member) builds the icon into the
  layout's DLL, so a new icon shows after a restart; **As a separate file** (`"file"`) installs it as an `.ico` of
  its own, which can be replaced without a restart.
- **Save icon as…** writes the `.ico` the file holds; **Remove** removes `indicatorIcon` (the file stays 0.5).

## Format versions

The editor opens, edits and saves format versions 0.4 to 0.8 and bundles the schema of each for the forms, which
follow the file's `kbl`. 0.5 adds one member, `targets.windows.indicatorIcon`; a 0.4 file stays valid as it is.
Opening and saving never change a byte you did not edit, and no edit (a target, a pinned default, a touch member)
changes the version, with two exceptions: setting the taskbar icon on a 0.4 file raises `"kbl"` to `"0.5"` (and a
`"$schema"` that names the 0.4 schema to the 0.5 one) in the same undo step, and the section says so once; writing a
0.8 member (below) raises the file to 0.8 the same way.
Removing the icon leaves the file at 0.5. yakbd 0.8.0 or later reads 0.5 files; an older one reports an error at
the field. 0.6 adds one loss kind, `klc.importPinsDropped`, which only an `onLoss` of a 0.6 file can name (the forms
offer it there); the editor does not raise a file to 0.6, and yakbd 0.9.0 or later reads 0.6 files. 0.7 adds eight loss kinds and one default rule
(`keymanDefault.touchFromHardware`), which only an `onLoss` of a 0.7 file can name, and maxima for six integers;
the editor does not raise a file to 0.7, and yakbd 0.10.0 or later reads 0.7 files. 0.8 adds `targets.hostLayout`,
`targets.qmk`, `targets.kanata`, `targets.dof`, `targets.akl`, `positions.<id>.finger`, `metadata.year` and
`metadata.url`, and their loss kinds and default rules; a fill on the **QMK, Kanata** page, and a **Pin … Defaults**
whose values include a 0.8 member, raise the file to 0.8 in the same undo step (no other edit does). yakbd 0.11.0 or
later reads 0.8 files.

A file of an earlier version (0.1, 0.2 or 0.3) still opens and saves as it is, but the tool does not read it, so
Validate shows its error at `kbl`. Such a file means the same as a 0.4 file: change `"kbl"` to `"0.4"` and
`"$schema"` to `https://yakbd.github.io/kbl-spec/schema/0.4/kbl.schema.json` (on the JSON page, or in any text
editor).

## Command-line options

- `--target NAME` picks the target for this run (`windows`, `macos`, `xkb`, `android`, `androidime`, `ios`,
  `chromeos`, `keyman`, `qmk`, `kanata`).
- `--build DIR` opens the layout, waits for the first check, builds into `DIR/<target>/`, builds the installer or
  archive there, saves the unedited layout there (it must be byte-identical to the opened file), prints one `check`
  line per step (`check <step> <target> PASS|FAIL ...`, with the report's counts) and quits.
- `--self-test --target NAME FILE` edits a copy (a key of the first hardware layer, and the long-press list of the
  first touch key), saves, reopens and validates it for that target.
