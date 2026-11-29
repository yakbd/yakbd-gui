# Targets: building for Windows, macOS, Linux, Android, iOS, ChromeOS and Keyman

A **target** is a platform the editor checks and builds a layout for. The editor makes none of the build decisions
itself: it runs the [`yakbd`](https://github.com/yakbd/yakbd-cli) tool with `-target` and shows what the tool reports.
One layout file is one keyboard on each target.

| target (Layout › Target) | `-target` | what Build makes |
|---|---|---|
| Windows | `windows` | layout DLLs, and an installer (`.exe`) |
| macOS | `macos` | a `.keylayout` file in a layout bundle, and a zip to hand out |
| Linux (XKB) | `xkb` | XKB symbols and Compose files for Wayland and X11, and an archive with an install script |
| Android (physical) | `android` | one APK with the layout for physical keyboards (a key character map); the APK is also what you install |
| Android (on-screen) | `androidime` | one APK: an on-screen keyboard (input method) built on the YAKBD Android runtime |
| iOS | `ios` | a folder with an Xcode project for one app with one keyboard extension, built on the YAKBD iOS runtime |
| ChromeOS | `chromeos` | an input-method extension folder, and its zip |
| Keyman | `keyman` | a Keyman package folder: its sources, and the `.kmp` when Keyman's `kmc` is installed; the archive is the `.kmp` alone (needs `kmc`) |

## Picking the target

The target is picked in two places, which always agree:

- **Layout › Target**.
- The list beside **Validate** in the Problems panel.

The editor remembers the pick. It offers only the targets the `yakbd` tool next to it can build; a tool from before
targets (yakbd 0.1.0-preview.3 and earlier) builds for Windows only, and the editor then works as it always did. It asks
the tool once, `yakbd targets -json`; a tool without that command (yakbd 0.2.0-preview.1 and earlier) is asked command
by command.

## What follows the target

- **Validate** (F7, and shortly after every change): `yakbd validate -target <target>` (Windows: `-windows`).
- **Layout › Pin … Defaults**: `yakbd pin -target <target>`; the values the tool chose are added to the file, as one
  undo step. Greyed out for a target without `pin`.
- **Layout › Build …** (Ctrl+B): into a folder, or, for the Android targets, into one `.apk` file you name.
- **Layout › Build … Archive** (Ctrl+Shift+B): one file (Windows: Build Installer). Greyed out for a target without an
  installer, and left out where the build is already the one file to install (Android).
- The form page of the target: **Windows Target**, **macOS Target**, **Linux Target**, **Android Target** (both
  Android targets), **iOS Target**, **ChromeOS, Keyman**.

The **Problems panel** shows the report of the last check or build: problems, the target's losses (`windows.*`,
`macos.*`, `xkb.*`, `android.*`, `androidime.*`, `ios.*`, `chromeos.*`, `keyman.*` and the general ones) and every
choice taken from a default rule (`windowsDefault.*`, `androidimeDefault.*`, ...). Entries that point into the file
open the field they concern (a touch key opens the Touch Layout page). After the target changes, the panel says
"changed since the last check" until the new check is done.

What each build writes, whether it is one file or a folder, and the file type in the Save dialog come from the tool
(its `compile -h` and `installer -h`).

## Runtimes (Android on-screen, iOS)

The on-screen targets put the layout into a prebuilt YAKBD keyboard runtime: an APK for **Android (on-screen)**, a
source folder for **iOS** (`yakbd compile -runtime`). Choose each one once in **Preferences › Runtimes**; Build asks
for it when it is missing. The Android APKs are signed with a test key the tool generates (the Problems panel warns
about it); sign a build for distribution with your own key with the `yakbd` tool. The iOS project is built and signed
in Xcode with your Apple team.

## Format versions

`targets.macos` and `targets.xkb` are new in format version 0.2; the Android, iOS, ChromeOS and Keyman targets and
the new touch members (hint, the next-keyboard function, a set's orientation, device class and system row, a layer's
row heights and return layer) are new in 0.3 (the kbl specification, §1.1). The editor reads 0.1, 0.2 and 0.3 files
and writes the lowest version that holds the file, as the `yakbd` tool does:

- Opening and saving never change the version: a file you did not edit is saved byte for byte.
- The forms of a file use the schema of its version. A target page of an older file says in which version it is new:
  the first value you set there raises `kbl` (and a `$schema` that names the older schema), in the same undo step as
  your edit. Pinning a newer target's defaults, or a touch edit that uses a 0.3 member, does the same.
- An edit that removes the last part a version needs lowers the file to the version it still needs (a 0.3 file whose
  last iOS choice you remove, and which has a macOS target, becomes 0.2). A file that needs less than it says stays
  as it is until such an edit.

## For checks without a person

- `--target NAME` picks the target for this run; `--runtime PATH` gives the runtime of that target for this run.
- `--build DIR` opens the layout, waits for the first check, builds into `DIR/<target>/`, builds the installer or
  archive there, saves the unedited layout there (it must be byte-identical to the opened file), prints one `check`
  line per step (`check <step> <target> PASS|FAIL ...`, with the report's counts) and quits.
- `--self-test --target NAME FILE` edits a copy (a key of the first hardware layer, and the long-press list of the
  first touch key), saves, reopens and validates it for that target.
- `tools/targets-check.sh <editor> <out> [layouts]` runs both for each layout and target, compares every result
  with what `yakbd` itself says about the layout, and writes `<out>/summary.txt` (one PASS/FAIL line per case).
  `TARGETS_RUNTIME_androidime` and `TARGETS_RUNTIME_ios` name the runtimes; `tools/runtime-stubs.sh <yakbd-cli
  checkout> <out>` writes stand-ins that build but do not type (the check is of the editor, not of the keyboards).
  The **Targets check** workflow (`.github/workflows/targets-check.yml`, started by hand) runs it on Linux
  (Ubuntu 22.04 under Xvfb) and on a macOS runner, with a `yakbd` built from a given yakbd-cli branch.
  `TARGETS_CLI=<yakbd> TARGETS_RUNTIMES=<stubs> tools/desktop-check.sh dist` runs it on KDE Plasma (X11) with the
  AppImage, and
  `tools/macos-desktop-check.sh` with `YAKBD_CLI` set checks the Layout › Target menu by UI scripting.
