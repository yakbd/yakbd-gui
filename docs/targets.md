# Targets: building for Windows, macOS, Linux, Android, iOS, ChromeOS and Keyman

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
- The form page of the target: **Windows Target**, **macOS Target**, **Linux Target**, **Android Target** (both
  Android targets), **iOS Target**, **ChromeOS, Keyman**.

The **Problems panel** shows the report of the last check or build: problems, the target's losses (`windows.*`,
`macos.*`, `xkb.*`, `android.*`, `androidime.*`, `ios.*`, `chromeos.*`, `keyman.*` and the general ones) and every
choice taken from a default rule (`windowsDefault.*`, `androidimeDefault.*`, ...). Entries that point into the file
open the field they concern (a touch key opens the Touch Layout page). After the target changes, the panel says
"changed since the last check" until the new check is done. **Problems** lists what needs attention (errors and
warnings, and the editor's own notes); information from the tool is under **All**. After a conversion (opening a
`.dll`, `.klc` or CLDR file) the conversion's own entries (what it dropped, changed or noticed) stay in the lists,
with **import** in the **From** column, through the checks that follow, until the file is saved or another one is
opened. Long messages wrap; each cell's tooltip has its whole text. The panel's height is kept when you drag it.

Fields for which the specification lists known values (for Windows: `registration.langId`, `keyboardType.type`)
are lists you can also type into: each item shows the value and what it means ("0438 — Faroese (Faroe Islands)"),
typing part of a name or a value finds it, and the meaning of the value in the field shows under it. A valid value
that is not in the list is kept and marked "not in the list of known values". After opening a Windows layout DLL
that names no language, the Problems panel shows a note that leads to `registration.langId`; the language is
optional, since an installer built without it uses the keyboard language that is active when it runs (the tool's
rule). With yakbd 0.6 or later every check of a Windows layout without it shows a warning at that field
(`installer.supplies`: leaving it out is fine, the installer then uses the active keyboard language; a value only
fixes the layout to one language), which replaces the note unless the note names the languages this computer files
the DLL under; a warning never blocks Build Installer.
Layout › Build Layout DLLs still needs it and says so.

What each build writes, whether it is one file or a folder, and the file type in the Save dialog come from the tool
(`yakbd targets -json`).

## Format versions

Layouts are format version 0.4, the one version the `yakbd` tool reads; the editor bundles its schema for the
forms. It never changes `kbl` or `$schema` by itself: opening and saving never change a byte you did not edit, and
no edit (a target, a pinned default, a touch member) changes the version.

A file of an earlier version (0.1, 0.2 or 0.3) still opens and saves as it is, but the tool does not read it, so
Validate shows its error at `kbl`. Such a file means the same as a 0.4 file: change `"kbl"` to `"0.4"` and
`"$schema"` to `https://yakbd.github.io/kbl-spec/schema/0.4/kbl.schema.json` (on the JSON page, or in any text
editor).

## For checks without a person

- `--target NAME` picks the target for this run.
- `--build DIR` opens the layout, waits for the first check, builds into `DIR/<target>/`, builds the installer or
  archive there, saves the unedited layout there (it must be byte-identical to the opened file), prints one `check`
  line per step (`check <step> <target> PASS|FAIL ...`, with the report's counts) and quits.
- `--self-test --target NAME FILE` edits a copy (a key of the first hardware layer, and the long-press list of the
  first touch key), saves, reopens and validates it for that target.
- `tools/targets-check.sh <editor> <out> [layouts]` runs both for each layout and target, compares every result
  with what `yakbd` itself says about the layout, and writes `<out>/summary.txt` (one PASS/FAIL line per case).
  The **Targets check** workflow (`.github/workflows/targets-check.yml`, started by hand) runs it on Linux
  (Ubuntu 22.04 under Xvfb) and on a macOS runner, with a `yakbd` built from a given yakbd-cli branch.
  `TARGETS_CLI=<yakbd> tools/desktop-check.sh dist` runs it on KDE Plasma (X11) with the AppImage, and
  `tools/macos-desktop-check.sh` with `YAKBD_CLI` set checks the Layout › Target menu by UI scripting.
