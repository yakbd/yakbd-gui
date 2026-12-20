# Targets: building for Windows, macOS, Linux, Android, iOS, ChromeOS, Keyman, QMK, Kanata and keyd

A layout file has a **core**: its keys, layers, dead keys, touch layers and behaviour. It also has the **outputs** it
adds, each a member of `targets`. An output is a translation of the core into one platform's or one file format's
terms: it loses what that platform or format cannot express, and it has settings of its own. The file builds for the
outputs it adds and for no other.

A **build target** is an output that **Layout › Build** makes. The editor makes none of the build decisions itself:
it runs the [`yakbd`](https://github.com/yakbd/yakbd-cli) tool with `-target` and shows what the tool reports.

| build target (`targets` member, `-target`) | what Build makes |
|---|---|
| Windows (`windows`) | layout DLLs, and an installer (`.exe`) |
| macOS (`macos`) | a `.keylayout` file in a layout bundle, and a zip to hand out |
| Linux (XKB) (`xkb`) | XKB symbols and Compose files for Wayland and X11, and an archive with an install script |
| Android (physical) (`android`) | a folder with a key character map (`.kcm`) for physical keyboards, its resources and the manifest `<receiver>` of an Android app |
| Android (on-screen) (`androidime`) | a folder with the Kotlin sources of an on-screen keyboard (input method service) and the manifest `<service>` of an Android app |
| iOS (`ios`) | a folder with the sources of one keyboard extension (Swift, `layout.json`, `Info.plist`) |
| ChromeOS (`chromeos`) | an input-method extension folder, and its zip |
| Keyman (`keyman`) | a Keyman package folder: its sources, and the `.kmp` when Keyman's `kmc` is installed; the archive is the `.kmp` alone (needs `kmc`) |
| QMK (`qmk`) | the `keymap.json` of a programmable keyboard that runs QMK firmware (one file; the firmware is built and flashed with QMK's own tools) |
| Kanata (`kanata`) | a Kanata configuration file (`.kbd`, one file) |
| keyd (`keyd`) | a keyd configuration file (`.conf`) and the compose lines its characters need, and an archive with an install script (`.tar.gz`) |

The other outputs are file formats that **File › Export** writes: MSKLC `.klc` (`klc`), CLDR Keyboard (`cldr`), VIA
(`via`), Vial (`vial`), dof (`dof`), akl.gg (`akl`) and kbdgen (`kbdgen`).

## Adding and removing outputs

- **File › New** starts from a small QWERTY layout in format 0.13 with the core only: no `targets`. The left pane shows the core
  pages (Keyboard, Touch Layout, Dead Keys, Metadata, Behaviour) and JSON.
- **Layout › Add Build Target…**, also the button under the left pane, lists the outputs the file does not add, each
  with one line of what it writes and what it needs. Adding one writes `"targets": {"<member>": {}}` as one undo
  step and opens its page. A build target the `yakbd` tool builds becomes the picked target, so the next check lists
  what it loses.
- keyd is new in format 0.13. Adding it to a file of format 0.12 also sets `"kbl": "0.13"` and the 0.13 `$schema`, in
  the same undo step, and the status bar says so in one line. A 0.12 file that adds no keyd stays 0.12.
- An output's page holds its settings, generated from the schema. A field left empty is absent from the file: the
  output takes the value of its own default rule there. The Problems panel's **Defaults** tab lists each value taken
  that way, and **Layout › Pin … Defaults** writes them into the file. Clearing every field of an output leaves
  `{}`, and the output stays added.
- **Layout › Remove Target…**, also the **Remove Target…** button at the foot of the output's page, asks first, then
  deletes the member and its settings as one undo step.
- The **Host Layout** page (`hostLayout`, the layout selected on the computer a programmable keyboard is plugged
  into) shows while the file has a `hostLayout` or adds QMK, VIA, Vial or Kanata.
- A file whose JSON names an output (on the JSON page, or in another editor) adds it in the same way, and the pages
  follow the file. keyd typed into a 0.12 file is the exception: the file stays 0.12 (Format version, below).

## Open and Import

- **File › Open** reads `.kbl.json` files of formats 0.12 and 0.13 (also a browser's second copy,
  `name.kbl (1).json`).
  Any other file is refused with a line that points to File › Import. A file of another format version is refused
  with the message `yakbd validate` gives for it.
- **File › Import** has one entry per format the `yakbd` tool reads (Windows layout DLL, MSKLC source, macOS
  keyboard layout, XKB symbols, Android key character map, Keyman `.kmn`, `.keyman-touch-layout` and `.kps`, kbdgen
  bundle, CLDR keyboard, QMK keymap, dof, akl.gg and keyd configuration). It runs `yakbd convert -from <format>`.
  The result is a new, unsaved layout in format 0.13 that adds the member of its source format only (a `.klc` adds
  `windows` and `klc`, a DLL `windows`, a `keymap.json` `qmk` and the host table, a keyd file `keyd`). Open Recent
  lists `.kbl.json` files only.
- A source of several layouts (a kbdgen bundle, a Keyman `.kps`) asks which one to import.
- A QMK `keymap.json` needs its board: the editor asks for the board's `info.json` (or a `.kbl.json` whose
  `targets.qmk` and host table the import takes), then, for an `info.json`, for the host's layout file. yakbd takes
  the keymap's own `layout` as the board's layout macro. Only layer 0 of a keymap is read (yakbd's
  [qmk.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/qmk.md) "Import";
  [dof-akl.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/dof-akl.md) for `.dof` and akl.gg).
- **File › Import › keyd Configuration** reads a keyd `.conf` file or one of keyd's layout snippets (a file without
  `[ids]` and without a suffix; the file dialog lists all files too). The layout section, its Shift and AltGr layers
  and the dead keys in the shape the keyd build writes become the layout. The Problems panel lists every other part
  of the file by kind (`keyd.sectionDropped`, `keyd.entryDropped`, `keyd.includeDropped`, ...), and the import keeps
  none of them (yakbd's [keyd.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/keyd.md)).

## Picking the target

The target is picked in two places, which always agree:

- **Layout › Target**.
- The list beside **Validate** in the Problems panel, shown when the file adds two build targets or more.

Both list the build targets the file adds and the `yakbd` tool builds (it is asked once with
`yakbd targets -json`). The editor remembers the pick. While the file does not add it, the target is the file's
first added build target. A file that adds none has no target: Validate checks the core, and Build, Pin and Build
Archive are greyed out.

## What follows the target

- **Validate** (F7, and shortly after every change): `yakbd validate -target <target>`.
- **Layout › Pin … Defaults**: `yakbd pin -target <target>`. The values the tool chose are added to the file, as one
  undo step. Greyed out for a target without `pin`.
- **Layout › Build …** (Ctrl+B): into a folder (or, for a target whose build is one file, into the file you name).
- **Layout › Build … Archive** (Ctrl+Shift+B): one file (Windows: Build Installer). Greyed out for a target without an
  installer (Android, iOS: their builds are app sources).

The **Problems panel** shows the report of the last check or build: problems, the target's losses (`windows.*`,
`macos.*`, `xkb.*`, `android.*`, `androidime.*`, `ios.*`, `chromeos.*`, `keyman.*`, `qmk.*`, `kanata.*`, `keyd.*` and the general ones) and
every choice taken from a default rule (`windowsDefault.*`, `androidimeDefault.*`, `keydDefault.*`, ...). Entries that point into the file
open the field they concern (a touch key opens the Touch Layout page). After the target changes, the panel says
"changed since the last check" until the new check is done. **Problems** lists what needs attention (errors and
warnings, and the editor's own notes); information from the tool is under **All**. After an import the conversion's
own entries (what it dropped, changed or noticed) stay in the lists, with **import** in the **From** column, through
the checks that follow, until the file is saved or another one is opened. Long messages wrap, and each cell's tooltip
has its whole text. The panel's height is kept when you drag it.

Fields for which the specification lists known values (for Windows: `registration.langId`, `keyboardType.type`)
are lists you can also type into: each item shows the value and what it means ("0438 — Faroese (Faroe Islands)"),
typing part of a name or a value finds it, and the meaning of the value in the field shows under it. A valid value
that is not in the list is kept and marked "not in the list of known values". After importing a Windows layout DLL
that names no language, the Problems panel shows a note that leads to `registration.langId`. The language is
optional, since an installer built without it uses the keyboard language that is active when it runs (the tool's
rule). Every check of a Windows layout without it shows the warning `windows.langIdMissing` at that field: a bare
DLL needs the language, and an installer takes it when it is installed. It replaces the note unless the note names
the languages this computer files the DLL under. When it names several of them, selecting the note shows **Fix:
Pick the Language from the Layout**: it imports the DLL again with `yakbd convert -langid auto`, which takes the
language and values of the registry entry whose Layout Text is a plain layout name (the tool's rule,
[dll-import.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/dll-import.md)). The conversion's report says
which entry it took, or why it took none. When the imported layout was edited, the editor first asks to save or
discard the edits. A check that is running ends first. The note offers it once per imported DLL. Build Installer
works without a language; Layout › Build Layout DLLs fails without it.
`"windows.langIdMissing": "error"` in `targets.windows.onLoss.kinds` makes the check fail without a language.

The Windows page also holds each key's **Windows name** (`targets.windows.keys.<position>.name`, the name Windows
shows for the key); the Keyboard page's key panel shows it while the file adds Windows.

What each build writes, whether it is one file or a folder, and the file type in the Save dialog come from the tool
(`yakbd targets -json`).

## QMK, Kanata and the host layout

A programmable keyboard sends key presses, not characters: each character of the layout is sent as the press that
types it under the **host layout**, the layout selected on the computer the keyboard is plugged into. `hostLayout`
is that table, and `targets.qmk` holds the board (its QMK keyboard name, layout macro and keys). What every member means
is in yakbd's [qmk.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/qmk.md),
[kanata.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/kanata.md) and the spec's `targets/qmk.md` and
`targets/kanata.md`.

**Fill from a file**, at the top of the QMK page and of the Host Layout page, fills these members from a file you
pick. The editor reads neither file: it runs `yakbd pin` and takes back only what it filled, as one undo step.

- **Board › Fill from info.json…** (QMK page) takes the board's QMK `info.json` (or `keyboard.json`):
  `targets.qmk.layout`, `keys` (each key's position, by yakbd's rule `positions`, and its matrix place), the USB ids
  in `targets.via` (`vendorId`, `productId`) when the file adds VIA, and the positions the board has and the file
  lacks. **Layout macro** names the board's `LAYOUT_<name>` (needed when the board has several; the tool's message
  names them) and **QMK keyboard name** sets `targets.qmk.keyboard` (the board's folder under `keyboards/`, not in
  an `info.json`). Both show the file's values until you type into them, and the fill passes them as
  `-board-layout` and `-keyboard`. The choices `pin` takes from default rules (keycodes, `keymap`, `layers`, ...)
  stay out of the file; **Layout › Pin QMK Defaults** writes them.
- **Host layout › Fill from a layout file…** (Host Layout page) takes the host's layout file (`.klc`, `.dll`,
  `.keylayout`, a `.kbl.json` or an XKB symbols file) into `hostLayout`.

What a fill writes replaces what the file has. With **QMK** as the target, **Layout › Build QMK Layout…** writes the
`keymap.json`; with **Kanata**, the `.kbd` file.

## keyd

The **keyd** page holds the members of `targets.keyd`, generated from the schema: **ids** (the keyboards the
configuration applies to, the lines of its `[ids]` section; default `*`, every keyboard), **name** (the layout's
section name), **keys** (a keyd key name per position), **capsLock** (`layer` or `host`), **deadKeys** (the dead
keys built as keyd layers, in order) and **onLoss**. A field left empty takes the value of keyd's default rule.

With **keyd** as the target, **Layout › Build keyd Layout…** runs `yakbd compile -target keyd` and writes the `.conf`
file and its compose lines. **Layout › Build keyd Archive…** runs `yakbd installer -target keyd` and writes a
`.tar.gz` with the `.conf`, the compose lines, `install.sh` and a README. keyd sends a character outside ASCII as a
compose sequence: it types in X11 and Wayland applications when the display server's layout is US and its input
method reads the compose lines, and it does not type on the text console. What the build and the install script do
is in yakbd's [keyd.md](https://github.com/yakbd/yakbd-cli/blob/main/docs/keyd.md) and the spec's `targets/keyd.md`.

## Export

**File › Export** lists the file formats the file adds and the `yakbd` tool writes, and writes the layout in one of
them with `yakbd convert -to <format>`: MSKLC `.klc`, CLDR Keyboard (`.xml`), **VIA Layout** (`.layout.json`) and
**Vial Layout** (`.vil`), both from `targets.qmk` (they need the VIA ids and each key's matrix place), **dof Layout**
(`.dof`), **akl.gg Layout** (`.jsonc`) and the **kbdgen** bundle (a folder made inside the folder you pick). The
export's report shows in the Problems panel with **export** in the **From** column.

The **Keyboard** page's key panel shows a position's **Finger** (`positions.<id>.finger`, `LP` left pinky to `RP`
right pinky); `.dof` and akl.gg files carry fingers.

## Taskbar icon (Windows)

The **Windows** page has a **Taskbar icon** section, below the generated fields. Windows shows a layout's icon
in a small square instead of the language's abbreviation ("ENG") in the taskbar's input indicator and the
Windows key + Space list, for the user who installs the layout, after they sign out and in. Microsoft does not
document this, so it is best effort (the spec:
[`targets/windows.md` §2.2](https://github.com/yakbd/kbl-spec/blob/main/targets/windows.md),
[`targets/windows-install.md` §7.2](https://github.com/yakbd/kbl-spec/blob/main/targets/windows-install.md)).

- **Choose…** opens a file dialog for `.png` and `.ico` files only. Dropping one such file onto the section does the
  same. Any other file is refused with one line. The editor converts nothing itself: it runs
  `yakbd icon <file> -json`. A PNG becomes an `.ico` with the frames 16 to 80 px, and an `.ico` is checked and kept byte
  for byte. The result goes into `targets.windows.indicatorIcon.ico` (base64) as one undo step. On an error nothing
  changes and the section shows the tool's message.
- The tool's warnings (an image that is not square and was centred on a transparent square, one smaller than 80 px
  and upscaled, an `.ico` that lacks sizes) show in the section and in the Problems panel, with **icon** in the
  **From** column, while the file holds that icon (undo takes them away, redo brings them back).
- The preview shows the icon as Windows draws it at 100, 125, 150 and 200 % display scaling (16, 20, 24 and 32 px),
  each on a light and a dark taskbar, from the frame Windows takes at that scaling (about twice the drawn size,
  scaled down smoothly).
- **Placement**: **In the layout DLL** (the default; written as no `placement` member) builds the icon into the
  layout's DLL, so a new icon shows after a restart. **As a separate file** (`"file"`) installs it as an `.ico` of
  its own, which can be replaced without a restart.
- **Save icon as…** writes the `.ico` the file holds, and **Remove** removes `indicatorIcon`.

## Format version

The editor reads and writes formats 0.12 and 0.13 (`"kbl": "0.12"`, `"kbl": "0.13"`) and bundles both schemas for
the forms. The forms follow the open file's version. Format 0.13 is 0.12 with `targets.keyd`. Opening and saving
never change a byte you did not edit. One edit changes `kbl` and `$schema`: adding keyd to a 0.12 file raises it to
0.13 (Edit › Undo takes it back). Typing `targets.keyd` into a 0.12 file on the JSON page does not raise it: the
file stays 0.12, the Problems panel shows the `kbl.schema` error that names the fix (set `"kbl"` to `"0.13"` and the
0.13 `$schema`), and the keyd page stays empty until the file is 0.13. New files and imports are format 0.13. A file of another version is refused at
File › Open with the message of the `yakbd` tool.

## Command-line options

- `--target NAME` picks the target for this run, among the build targets the file adds (`windows`, `macos`, `xkb`,
  `android`, `androidime`, `ios`, `chromeos`, `keyman`, `qmk`, `kanata`, `keyd`).
- `--build DIR` opens the layout, waits for the first check, builds into `DIR/<target>/`, builds the installer or
  archive there, saves the unedited layout there (it must be byte-identical to the opened file), prints one `check`
  line per step (`check <step> <target> PASS|FAIL ...`, with the report's counts) and quits. A file that adds no
  build target fails the `target` step.
- `--self-test [--target NAME] FILE` edits a copy (a key of the first hardware layer, and the long-press list of the
  first touch key), saves, reopens and validates it for that target. Without `--target`, it validates it for the file's one added
  build target, or its core when it adds none (a file that adds several needs `--target`).
