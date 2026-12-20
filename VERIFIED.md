# What is verified

Status on 2026-12-20: Qt 6.12.1, editor 0.13.0, bundled yakbd CLI 0.13.0 (earlier sections: 0.12.2, 0.12.1, 0.12.0, 0.11.0, 0.10.1, 0.10.0, 0.9.2, 0.9.1, 0.9.0, 0.8.0, 0.7.2, 0.7.1, 0.7.0, 0.6.2, 0.6.1, 0.6.0, 0.5.2, 0.5.1, 0.5.0, 0.4.0, 0.3.0-preview.2, 0.3.0-preview.1, 0.2.0-preview.1, 0.1.0-preview.3,
0.1.0-preview.2, and 0.1.0-preview.1 for the first Windows guest run). The sections below were checked on 0.1.0
development builds in the development repository before publication (date and runner image given). From the first release,
0.1.0-preview.1, runs of this repository's workflows are cited by their id (`https://github.com/yakbd/yakbd-gui/actions/runs/<id>`).

Earlier versions shipped different files: up to 0.1.0-preview.1 one `yakbd-setup.exe` with the editor and the CLI in
one folder, plus a Windows zip and a Linux tarball. The history sections below name those files as they were then.
Since 0.1.0-preview.3 a release has `yakbd-gui-setup.exe` (editor and CLI, in `YAKBD\Editor` and `YAKBD\CLI`), a `.dmg`,
an AppImage, the AppImage runtime sources and `SHA256SUMS`.

## Release 0.1.0-preview.1 (history)

That release and its files were removed when 0.1.0-preview.3 shipped. There is no editor 0.1.0-preview.2: from
0.1.0-preview.3 on the editor's version follows the CLI's.

| check | where | result |
|---|---|---|
| build and all tests on Linux (Ubuntu 22.04 container), Windows (`windows-2025`) and macOS (`macos-15`); each package's `--self-test` reports `YAKBD Editor 0.1.0-preview.1` and validates with the bundled yakbd 0.1.0-preview.2; Windows and macOS window grabs light and dark; `yakbd-setup.exe` carries the released `yakbd.exe` (SHA-256 compared) | Packages run [46003103416](https://github.com/yakbd/yakbd-gui/actions/runs/46003103416), 2026-11-27 | pass |
| the release files: `SHA256SUMS`, a build provenance attestation for every file (`gh attestation verify`), the editor's LICENSE, NOTICE and licence texts and the CLI's LICENSE and NOTICE in the zip, tarball, AppImage and `.dmg` (the setup's payload is the zip's folder) | the draft release, checked after download | pass |
| a rehearsal of the same workflow (`0.1.0-rehearsal.1`, draft and tag deleted afterwards) | Packages run [46002079436](https://github.com/yakbd/yakbd-gui/actions/runs/46002079436) | pass |

The repository was renamed from `yakbd/kbl-gui` to `yakbd/yakbd-gui` after this release; releases from
0.1.0-preview.3 on verify with `gh attestation verify <file> -R yakbd/yakbd-gui`.

From 0.1.0-preview.3 a release has fewer files: one `yakbd-gui-setup.exe` for every Windows architecture (the editor
for x64 and ARM64, built with MSVC, in `YAKBD\Editor\` with Qt in `qt\`; the CLI in `YAKBD\CLI\`; the sections below
used MinGW and x64 only), the `.dmg`, the AppImage and its runtime sources. The Windows zip and the Linux tarball are
gone; the distribution checks below ran the tarball, which held the same files as the AppImage.

The release's `yakbd-gui-setup.exe` in the Windows 11 guest (install, change, the takeover of earlier installs,
uninstall, with `yakbd-cli-setup.exe`) is checked before the release is published; its result is added here.

## After 0.1.0-preview.1 (development builds, 2026-11-27)

| check | where | result |
|---|---|---|
| the two-installer layout with yakbd-cli 0.1.0-preview.3: `yakbd-gui-setup.exe` (56.7 MB, compressed payload) built by the tag's `toolsetup -editor`, its `yakbd.exe` for x86, x64 and ARM64 byte-identical to the ones in the released `yakbd-cli-setup.exe` (which `cli-release.sh` rebuilds byte for byte from the tag) | Packages run [46072344020](https://github.com/yakbd/yakbd-gui/actions/runs/46072344020) | pass |
| that setup on an x64 and an ARM64 runner: `/quiet` installs Editor and CLI with PATH off (`YAKBD\CLI\`, `YAKBD\Editor\` with Qt in `qt\`, one Installed apps entry "YAKBD", the Start-menu shortcut); the installed editor's `--self-test` with a PATH of Windows only uses `..\CLI\yakbd.exe`; `REMOVE=Editor REMOVEUSERDATA=1` keeps the CLI and removes the settings; `/x` leaves nothing | same run | pass on both |
| the payload in the install layout with a PATH of Windows only: every `Qt6*.dll` loaded from `Editor\qt\` (the private assembly), light and dark grabs | same run | pass on both |
| a rehearsal of the release (`0.1.0-rehearsal.2`: the five files, `SHA256SUMS`, attestations, licence files in the AppImage; draft and tag deleted afterwards) | Packages run [46073085714](https://github.com/yakbd/yakbd-gui/actions/runs/46073085714) | pass |
| Windows x64 and ARM64 built natively with MSVC (`windows-2025`, `windows-11-arm`), all tests on both, each payload's `--self-test` and FluentWinUI3 grabs light and dark | Packages run [46018326475](https://github.com/yakbd/yakbd-gui/actions/runs/46018326475) | pass |
| one `yakbd-setup.exe` made on Linux by the CLI tag's `toolsetup`: `yakbd.exe` for x86, x64 and ARM64, each byte-identical to the one in the 0.1.0-preview.2 release zips, and the editor for x64 and ARM64 (219 files, 208 MB) | same run | pass |
| that setup installed `/quiet` on an x64 and on an ARM64 runner: the files in Program Files, the installed editor's `--self-test` with the `yakbd.exe` beside it, uninstall `/x /quiet` removes the folder | same run | pass on both |
| macOS, the main window with the native platform (cocoa): ⌘Z / ⇧⌘Z undo and redo, the appearance switches at once (`tst_window`; it checks ⌘, for Settings from the next run on, where an empty key sequence no longer skips) | Packages run [46020289966](https://github.com/yakbd/yakbd-gui/actions/runs/46020289966), `macos-15` | pass |
| macOS, the packaged app driven by System Events (UI scripting was allowed on the runner): the menu bar is the system one (Apple, YAKBD, File, Edit, View, Layout, Help); the application menu holds About, Preferences… and Quit, moved there by Qt from Help, Edit and File | same run (`tools/macos-desktop-check.sh`) | pass (the menu then said "YAKBD"; the bundle name is "YAKBD Editor" since) |
| macOS, the system switched to dark while the app ran: the app followed without a restart | same run | pass |
| macOS, File › Open: the native open panel (NSOpenPanel, with Favorites, iCloud and tags), screenshot by `screencapture` | same run | pass |
| KDE Plasma on X11 (Fedora 43 container, Xvfb): the AppImage follows the Breeze Light and Breeze Dark colour schemes of `kdeglobals` (Qt's built-in KDE theme; the Plasma platform-theme plugin is built against the system's Qt and does not load into the AppImage's Qt) | `tools/desktop-check.sh`, rootless Docker | pass |
| KDE's own file dialog through the XDG desktop portal (`QT_QPA_PLATFORMTHEME=xdgdesktopportal`, xdg-desktop-portal-kde) | same | pass (a window of xdg-desktop-portal-kde; screenshot) |
| Wayland: weston (headless) and KWin (`--virtual`), `QT_QPA_PLATFORM=wayland`: the editor's window renders; on KWin it follows Breeze Light/Dark | same | pass |
| the AppImage on Ubuntu 22.04, 24.04, 26.04, Debian 12 and Fedora 43: self-test, offscreen window, X11 + GTK light and dark | `tools/distro-check.sh` | pass |

## Targets: macOS and Linux (XKB), format version 0.2 (development builds, 2026-11-28)

The target picker (docs/targets.md) with a yakbd built from yakbd-cli `main` (it has the macos and xkb targets; no
release has them yet). `tools/targets-check.sh` opens the two 0.2 examples and `minimal-qwerty` (0.1), picks each
target, validates, builds, builds the installer or archive and saves unchanged, and compares each step with yakbd's
own verdict (a layout that does not build for a target passes when the editor refuses it too).

| check | where | result |
|---|---|---|
| all tests (also: pin macOS and XKB defaults into a 0.1 file makes it 0.2 in one undo step; the picker and Validate fit at 760 px; the first macOS value typed into a 0.1 file keeps the field's focus) and the targets check, Linux under Xvfb | Targets check run [46115161464](https://github.com/yakbd/yakbd-gui/actions/runs/46115161464), Ubuntu 22.04 container | pass, 45 of 45 cases |
| the same on macOS (native style, cocoa), plus the desktop checks: Layout › Target lists Windows, macOS, Linux (XKB) and ticks macOS when chosen (System Events) | same run, `macos-15` | pass, 51 of 51 |
| the AppImage on KDE Plasma (X11) with `TARGETS_CLI`: the targets check, and the other desktop checks unchanged | `tools/desktop-check.sh`, rootless Docker | pass, 45 of 45 |
| the tests with the pinned yakbd 0.1.0-preview.3 (no targets: Windows only, the old command lines; the target tests skip) | Linux run [46115161626](https://github.com/yakbd/yakbd-gui/actions/runs/46115161626) | pass |

## Touch Layout page and the Android, iOS, ChromeOS and Keyman targets, format version 0.3 (development builds, 2026-11-28)

With a yakbd built from yakbd-cli `main` (it has the five 0.3 targets; no release has them yet). The targets check
adds the two 0.3 touch examples and the five targets; the on-screen targets build on stand-in runtimes
(`tools/runtime-stubs.sh`), so these runs check the editor, not the keyboards they build.

| check | where | result |
|---|---|---|
| all tests (also: the 0.3 version rule against the bundled schemas; touch views and edits; each new target's output kind, runtime and build; Derive from Hardware adds only touch and keys; the touch page by keyboard: arrow keys, Enter, Tab to the long-press list, a typed choice, save and reopen) and the targets check, Linux under Xvfb | Targets check run [46184604986](https://github.com/yakbd/yakbd-gui/actions/runs/46184604986), Ubuntu 22.04 container | pass, 200 of 200 cases |
| the same on macOS, plus the desktop checks: Layout › Target lists the eight targets and ticks macOS when chosen | same run, `macos-15` | pass, 206 of 206 |
| the AppImage on KDE Plasma (X11) with `TARGETS_CLI` and `TARGETS_RUNTIMES`: the targets check, and the other desktop checks unchanged | `tools/desktop-check.sh`, rootless Docker | pass, 200 of 200 |
| the tests with the pinned yakbd 0.2.0-preview.1 (no 0.3 targets: their tests skip) | Linux run [46184568692](https://github.com/yakbd/yakbd-gui/actions/runs/46184568692) | pass |

## The editor on Qt Widgets (development builds, 2026-11-29)

The user interface moved from Qt Quick to Qt Widgets (WinUI3Style and QWindowKit on Windows). These checks ran
locally, without GitHub runners: Linux in containers, Windows in an offline Windows 11 x64 VM without GPU with a
local MinGW (llvm-mingw) cross build; releases are built with MSVC, which these runs did not use.

| check | where | result |
|---|---|---|
| all tests: core, CLI integration with the pinned yakbd 0.3.0-preview.2 (earlier runs: 0.3.0-preview.1, 0.2.0-preview.1), the widget tests (`tst_mainwindow`, `tst_forms`, `tst_keyboard`, `tst_problems`, `tst_touch`, `tst_touchkey`, `tst_a11y`, `tst_contrast`, `tst_winshell`), screenshots light and dark | Ubuntu 22.04 build container (`tools/docker/build.Dockerfile`), offscreen and Xvfb | pass, 14 of 14 |
| AppImage: `--self-test`, offscreen window, X11 + GTK light and dark windows, the AppImage's self-test | Ubuntu 22.04, 24.04, 26.04, Debian 12, Fedora 43 in containers (`tools/distro-check.sh`) | pass |
| AppImage on KDE Plasma (X11, Breeze light and dark), KDE's file dialog through the portal, Wayland (weston; KWin dark and light) | `tools/desktop-check.sh`, Docker | pass |
| the cross-built tests and editor checks in the VM at 150 % display scale: all widget and core tests, self-test, Windows build steps, WinUI3Style grabs light and dark, Alt+F menu frames, fallback to `windows11` without the plugin, high contrast (Fusion), UI Automation smoke | offline Windows 11 x64 VM (`tools/win-test-bundle.sh`, `tests/windows/run.ps1`) | pass, 207 passed, 3 skipped with yakbd 0.2.0-preview.1 (no `targets -json`, no Android target); with yakbd 0.3.0-preview.1 at 150 % and 100 %: 209 passed, 1 skipped (no standard Preferences shortcut on Windows) |
| the package layout (`YAKBD\Editor\` with Qt in `qt\` as a private assembly, the WinUI3Style plugin in `qt\plugins\styles\`, the CLI in `YAKBD\CLI\`) with a PATH of Windows only: no DLL beside the exe, self-test with `..\CLI\yakbd.exe`, Qt and the plugin loaded from `qt\`, `style=winui3` | same VM, MinGW build of that layout | pass |
| View › Appearance on Windows: System, Light and Dark each with Windows in light and in dark app mode; the window and an open menu (screen grabs) in the chosen appearance, also after a switch while running (`tst_winshell`); WinUI3Style's acrylic menus granted at the menu's first frame | same VM, 100 %, editor after 0.3.0-preview.1 | pass (12 of 12; the release before followed the Windows setting only) |
| menus open with one fade: the opacity of an opening menu only rises (traced per write), with Qt's own menu fade off while WinUI3Style animates menus; with both on, the opacity fell back part-way many times while the menu opened | same VM, 100 % | pass |
| Problems table header under the Mica style sheet: labels whole (the style sheet gives header sections their padding) | WinUI3Style built for Linux, the same style sheet, Xvfb | pass |

The VM ran a build that cleared the window's palette for Mica instead of the style sheet; the Windows build here
(the style sheet with its header rule) differs in that and has not run in the VM yet.

Not run yet for the Widgets editor: the MSVC builds of WinUI3Style and QWindowKit (x64 and ARM64) and the release
workflow's Windows jobs (their tests run offscreen there, the VM used the Windows platform). macOS (the `macos` style,
the `.dmg`, all tests, window grabs and the desktop checks) passed in Packages run
[46263809514](https://github.com/yakbd/yakbd-gui/actions/runs/46263809514).

## Linux

| check | where | result |
|---|---|---|
| unit tests: byte-exact round trip of every spec example, one-line edits, undo/redo, JSON Pointers, parse errors with line and column | CI on push, Ubuntu 22.04 container (the release build host), every push since the first | pass |
| editor views and edits: layers, keyboard, bindings, Caps Lock fallback, dead keys, schema forms, pin merge, report pointers (format 1 and the 0.1.0-preview.1 shape) | same | pass |
| QML (Qt Quick Test, offscreen; until the Widgets editor): arrow-key navigation, Enter edits, code points, generated form, dead keys, navigation from a report pointer | same | pass |
| with the released CLI: open, edit keys, save, reopen, `yakbd validate -windows` passes; import `.klc`, CLDR XML and a DLL; pin (then `-strict-defaults` passes); compile; installer | same, yakbd 0.1.0-preview.2 (and 0.1.0-preview.1 locally) | pass |
| screenshots light and dark (Fusion, GTK 3 platform theme, Xvfb), checked for contrast and light/dark | same; artifact `screenshots-linux` | pass |
| tarball and AppImage: `--self-test`, offscreen window, X11 + GTK light and dark windows from the unpacked tarball, the AppImage's self-test | Ubuntu 22.04, 24.04, 26.04, Debian 12, Fedora 43 in containers (`tools/distro-check.sh`) | pass |

The full test suite runs on Ubuntu 22.04 only; on the other distributions the packages were run, not the tests.

## Windows

| check | where | result |
|---|---|---|
| build (MinGW 15.1), all tests, zip, package `--self-test`, FluentWinUI3 window grabs light and dark | Packages workflow, `windows-2025` runner, 2026-11-27 (two runs: zip; zip and `yakbd-setup.exe`) | pass |
| `yakbd-setup.exe` carries the released `yakbd.exe` (byte-identical to the 0.1.0-preview.2 release zip's, checked in the workflow) | Packages workflow, `windows-2025`, 2026-11-27 | pass |
| the zip of the first of those runs in an offline Windows 11 x64 guest without GPU: self-test (open, edit, save, reopen, validate with the bundled CLI); default renderer works (Direct3D 11 on the Microsoft Basic Render Driver; no fallback needed); follows the Windows app light/dark setting in three views; the native File Open dialog | Hyper-V guest, scripted, run as the signed-in user | 10 passed, 0 failed |
| `yakbd-setup.exe` of the second run in the same guest: quiet install on a clean machine (editor and CLI in one folder, folder on the machine Path, 111 editor files recorded), `where yakbd` and `yakbd version` in a new program, the installed editor's self-test, its window light and dark (Direct3D 11, Basic Render Driver; 992x672, fits the 1024x720 work area), the CLI-only setup over it (editor files removed) and back (restored), self-test again, uninstall leaves no entry, folder or Path entry | Hyper-V guest, scripted | 8 passed, 3 failed: the three failures are a bug of the check script, not of the installer (Windows PowerShell 5.1 gives a single registry item no `.Count`, so "one Installed apps entry" printed an empty count; the same lines show one entry's version, and the uninstall check found none). The script is fixed; the run was not repeated |

## macOS

| check | where | result |
|---|---|---|
| universal build (x86_64 + arm64), all tests offscreen, `.dmg`, the CLI joined with `lipo` into a universal binary inside the app, ad-hoc signature, `--self-test` from the mounted `.dmg`, macOS-style window grabs light and dark | Packages workflow, `macos-15` runner, 2026-11-27 | pass |

An earlier run the same day found that the app's executable "YAKBD" and the CLI "yakbd" collide on the
case-insensitive file system; the app is "YAKBD Editor.app" since.

## Update check (development build, 2026-11-30)

| check | where | result |
|---|---|---|
| `tst_updates`: the CLI's `version -check -json` answers (newer, same, older, failed, a yakbd without `-check`, not JSON), when an automatic check is due, the kept time, version found and dismissed version, Help › Check for Updates…, Download, Dismiss, Preferences › Updates; with the real yakbd (yakbd-cli main) against a `release.json` served on 127.0.0.1: newer, up to date, nothing listening | Linux (Ubuntu 22.04 container) and the Windows 11 guest at 100 % and 150 % (that case skipped on Windows: no Qt Network) | pass |
| the editor with the real `yakbd.exe` and `YAKBD_UPDATE_URL` on a local server: the bar for a newer version, "up to date" and a refused connection, light and dark (Mica), at 100 % and 150 %; Help › Check for Updates… in the Help menu; the Preferences switch | Windows 11 guest, screen grabs | pass |
| the system-wide default: `checkForUpdates` = `false` in `HKEY_LOCAL_MACHINE\Software\YAKBD\YAKBD Editor` stops the automatic check (no request), without it the check runs (one request); the same with `/etc/xdg/YAKBD/YAKBD Editor.conf`, and a user setting `true` wins over it | Windows 11 guest; Linux container | pass |

## Download and install (development build, 2026-12-01)

| check | where | result |
|---|---|---|
| `tst_updates`: Download and install with a fake yakbd (the `-download` command line, JSON Lines with progress, the downloaded file and its kind, Install now opening the setup, an AppImage started, a failed start, yakbd's error and a yakbd without `-download` with Open release page, Cancel deleting the partial file, a check during a download keeping the bar, Install now asking to save: Cancel keeps the window, Discard closes it); with the real yakbd (yakbd-cli main) a file downloaded from 127.0.0.1 and checked | Linux (Ubuntu 22.04 container); the fake-yakbd part also in the Windows 11 guest | pass |
| the installed editor (a cross-built test build) with `YAKBD_UPDATE_URL` on 127.0.0.1: the bar, Download and install into Downloads with the download mark, Install now closing the editor and starting the setup through the shell; the setup asking to close the editor opened again, then installing without a restart | Windows 11 guest, run elevated (the unelevated path with its permission prompt: release 0.6.0 below) | pass |

Not checked yet: the macOS disk image opened by Install now; a real AppImage starting the next AppImage (the start is
tested with a recorded starter only).

Not checked yet: the macOS system-wide default
 (`/Library/Preferences/io.github.yakbd.YAKBD Editor.plist`).

## Character picker (development build, 2026-12-01)

| check | where | result |
|---|---|---|
| `tst_charpicker`: the bundled names (UCD 18.0.0: 46 524 names with the Hangul syllables, 22 derived ranges), search by name words, by `U+`/`0x`/bare hex, by pasted text (also decomposed), combining marks on U+25CC, no control found by name, typed controls and unassigned code points, never surrogates; a full search under 50 ms (measured: loading 3-16 ms once, the worst searches 1-9 ms); inserting into the selected key's Code points (` U+XXXX`) and Text (the character) as one undo step each, another key selected while the picker stays open, Enter in the search, a hidden field taking nothing, recent picks first, Esc, the remembered place; `genucdnames` on a sample | Linux (Ubuntu 22.04 container) and the Windows 11 guest at 150 % (WinUI3Style) | pass |
| `tst_charpicker::nothingClippedAtTheRight`: no field, button or label of the key panel, the touch key panel and the Dead Keys page is cut off at the right, in the smallest window at the application font and at 1.5 times it (the panels are never narrower than their content; the keys beside them scroll) | Linux (Ubuntu 22.04 container) and the Windows 11 guest at 150 % (WinUI3Style, where the fields used to run past the panel's edge) | pass |
| the picker opened beside the main window with `--picker tilde` and `--picker acute`, light and dark, WinUI3Style: screen grabs and the picker's own grabs (mean brightness 238-242 light, 43-48 dark); the key panel's fields and the picker buttons after their labels inside the panel | Windows 11 guest, 150 % | pass |

## Release 0.13.0 (2026-12-20)

Bundled yakbd 0.13.0 and the spec copies of formats 0.12 (kbl-spec v0.12.1) and 0.13 (kbl-spec v0.13.0): the keyd
target, its page, File › Import › keyd Configuration, and the version raise of a 0.12 file that adds keyd.

| check | where | result |
|---|---|---|
| the spec 0.12 and 0.13 copies equal kbl-spec v0.12.1 and v0.13.0 byte for byte and their pins; the pinned `SHA256SUMS` hash of yakbd v0.13.0 | `cmake -DFETCH=ON -P tools/spec-copies.cmake`, `tools/fetch-cli.cmake` | pass |
| all 21 tests with yakbd 0.13.0, including `tst_document` (two versions, keyd raises a 0.12 file to 0.13 in one undo step) and `tst_formats` keyd cases (Add Build Target, page fields, the keyd default kinds, the build folder with `.conf` and `.compose`, the `.tar.gz` archive, importing the built `.conf` and a layout snippet) | Linux (Ubuntu 22.04 container) | pass |
| the editor refuses a yakbd older than 0.13 (New and the imports write format 0.13 files): with `tst_updates`' stand-in yakbd still reporting 0.12.0, the update checks failed with "yakbd 0.12.0 is not supported; use 0.13 or a later 0.x release" (the stand-in now reports 0.13.0) | Linux (Ubuntu 22.04 container) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64, with the setup tests) and macOS; packages self-tested; a rehearsal first | Packages runs [50645729268](https://github.com/yakbd/yakbd-gui/actions/runs/50645729268) (rehearsal) and [50646988267](https://github.com/yakbd/yakbd-gui/actions/runs/50646988267) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.13.0), a build provenance attestation for every package; the AppImage carries yakbd 0.13.0 | the draft release, checked after download | pass |

Not checked here: a keyd build installed on a running keyd daemon (yakbd's keyd.md says how its output is checked).

## Release 0.12.2 (2026-12-14)

Bundled yakbd 0.12.2 and the spec 0.12 copies at kbl-spec v0.12.1: the forms show the schema's descriptions as
reworded there. Validation and the editor's code are unchanged from 0.12.1.

| check | where | result |
|---|---|---|
| the spec 0.12 copies equal kbl-spec v0.12.1 byte for byte and their pins; the pinned `SHA256SUMS` hash of yakbd v0.12.2 | `cmake -DFETCH=ON -P tools/spec-copies.cmake`, `tools/fetch-cli.cmake` | pass |
| all 21 tests with yakbd 0.12.2; the Windows page of `windows-features.kbl.json`, grabbed offscreen, shows the new help text of useTableA | Linux (Ubuntu 22.04 container) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64, with the setup tests) and macOS; packages self-tested; a rehearsal first | Packages runs [49406279411](https://github.com/yakbd/yakbd-gui/actions/runs/49406279411) (rehearsal) and [49408148278](https://github.com/yakbd/yakbd-gui/actions/runs/49408148278) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.12.2), a build provenance attestation for every package; the AppImage carries yakbd 0.12.2 | the draft release, checked after download | pass |

## Release 0.12.1 (2026-12-13)

Bundled yakbd 0.12.1: the setup wizard names what its main button does. The editor itself is unchanged from 0.12.0.

| check | where | result |
|---|---|---|
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64, with the setup tests) and macOS; packages self-tested; a rehearsal first | Packages runs [49141636665](https://github.com/yakbd/yakbd-gui/actions/runs/49141636665) (rehearsal) and [49143534772](https://github.com/yakbd/yakbd-gui/actions/runs/49143534772) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.12.1), a build provenance attestation for every file; the AppImage carries yakbd 0.12.1 | the draft release, checked after download | pass |
| over the released 0.12.0 (installed with `/quiet`), the released 0.12.1 setup's wizard: choose page "Change YAKBD"; ready page "Ready to upgrade" with Upgrade; Back, the editor unticked: the choose page title stays, the ready page says "Ready to change" with Change; ticked again: Upgrade; the finish page "YAKBD was upgraded" (exit 0, editor and CLI 0.12.1); the same setup again: "Ready to repair" with Repair, finish "YAKBD was repaired" | Windows 11 guest (window messages to the wizard's controls) | pass |

## Release 0.12.0 (2026-12-13)

Bundled yakbd 0.12.0 and the spec 0.12 copies at kbl-spec v0.12.0 (format 0.12: a file builds only the targets it
adds). The earlier sections describe releases of withdrawn format versions.

| check | where | result |
|---|---|---|
| the spec 0.12 copies equal kbl-spec v0.12.0 byte for byte and their pins; the pinned `SHA256SUMS` hash of yakbd v0.12.0 | `cmake -DFETCH=ON -P tools/spec-copies.cmake`, `tools/fetch-cli.cmake` | pass |
| build and all 21 tests with yakbd 0.12.0 | Linux (Ubuntu 22.04 container) | pass |
| `tools/targets-check.sh` on the five default layouts, each with the target added: 250 of 250 cases agree with yakbd; the two builds yakbd itself refuses are Windows DLLs of layouts without `langId` (`windows.langIdMissing`) | Linux (Ubuntu 22.04 container, offscreen) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [49109207703](https://github.com/yakbd/yakbd-gui/actions/runs/49109207703) (rehearsal) and [49110298427](https://github.com/yakbd/yakbd-gui/actions/runs/49110298427) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.12.0), a build provenance attestation for every file; the AppImage carries yakbd 0.12.0 | the draft release, checked after download | pass |
| the released setup installs editor and CLI 0.12.0; File › New: the left pane shows the core pages only; Add Build Target › Windows adds the Windows page; `langId` 0406 typed into its field; Save As writes a file whose `targets` holds `windows` only; `--build` of that file: the editor's installer installs and 7 keys type as the file says; File › Open of a `.dof` file is refused with the editor's message | Windows 11 guest (UI Automation) | pass |
| File › Import › dof Layout (.dof): the imported layout adds `dof` only (left pane: core pages and dof); Add Build Target › Windows, `langId` 0406, Save As: `targets` holds `dof` and `windows`; the editor's installer installs and 10 keys type the Colemak letters | Windows 11 guest (UI Automation) | pass |

## Release 0.11.0 (2026-12-13)

Bundled yakbd 0.11.0 and the spec 0.8 copies at kbl-spec v0.8.0 (format 0.8: QMK, VIA, Vial, Kanata, `.dof`, akl.gg).
Opening a `keymap.json` leaves the board's layout macro to yakbd, which takes the keymap's own `layout`.

| check | where | result |
|---|---|---|
| the spec 0.8 copies equal kbl-spec v0.8.0 byte for byte and their pins; the pinned `SHA256SUMS` hash of yakbd v0.11.0 | `cmake -DFETCH=ON -P tools/spec-copies.cmake`, `tools/fetch-cli.cmake` | pass |
| build and all 21 tests with yakbd 0.11.0 (`tst_formats` runs its CLI cases: fills, QMK and Kanata builds, the four exports, opening `keymap.json`, `.dof` and akl.gg files) | Linux (Ubuntu 22.04 container) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [49094393955](https://github.com/yakbd/yakbd-gui/actions/runs/49094393955) (rehearsal) and [49095330558](https://github.com/yakbd/yakbd-gui/actions/runs/49095330558) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.11.0), a build provenance attestation for every file; the AppImage carries yakbd 0.11.0 | the draft release, checked after download | pass |
| the released setup installs editor and CLI 0.11.0; `--build` of a layout imported from a `.dof` file (with the `onLoss` lines and LANGID of yakbd's dof-akl.md §3): validate, layout DLLs, installer, save unchanged; the editor's installer installs and 10 keys type as the file says | Windows 11 guest | pass |
| `C:\Windows\System32\kbdus.dll` opened: the information note under All names the 7 languages the computer lists the file under; Fix: Pick the Language from the Layout imports it again with `-langid auto`, and the Windows Target page shows `langId` 0409 (the installed CLI alone: 7 candidates by default, 0409 with `-langid auto`) | Windows 11 guest (UI Automation) | pass |

## Release 0.10.1 (2026-12-09)

Bundled yakbd 0.10.1 and the spec 0.7 copies at kbl-spec v0.7.1 (the same bytes as v0.7.0). The checks of a Windows
layout without `registration.langId` show the warning `windows.langIdMissing` at the field (format 0.7.1: a warning
by default); Layout › Build Layout DLLs still needs the language.

| check | where | result |
|---|---|---|
| the spec 0.7 copies equal kbl-spec v0.7.1 byte for byte and their pins; the pinned `SHA256SUMS` hash of yakbd v0.10.1 | `cmake -DFETCH=ON -P tools/spec-copies.cmake`, `tools/fetch-cli.cmake` | pass |
| build and all 20 tests with yakbd 0.10.1 (`tst_problems` takes `windows.langIdMissing` as a warning) | Linux (Ubuntu 22.04 container) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [48412201413](https://github.com/yakbd/yakbd-gui/actions/runs/48412201413) (rehearsal) and [48414346313](https://github.com/yakbd/yakbd-gui/actions/runs/48414346313) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.10.1), a build provenance attestation for every file; the AppImage carries yakbd 0.10.1 | the draft release, checked after download | pass |

## Release 0.10.0 (2026-12-09)

Bundled yakbd 0.10.0 and the spec 0.7 copies at kbl-spec v0.7.0 (format 0.7: every refusal has a way through the
file). The editor follows a 0.7 file's schema like 0.4 to 0.6 and never raises a file to 0.7. A failed build names
the tool's reason (yakbd 0.10.0 reports it as the error `build.failed`); the Windows language check follows yakbd
0.10.0 (`windows.langIdMissing` at the field, as the DLL build).

| check | where | result |
|---|---|---|
| the spec 0.7 copies equal kbl-spec v0.7.0 byte for byte and their pins; the pinned `SHA256SUMS` hash of yakbd v0.10.0 | `git show` of the tag's files, `sha256sum` | pass |
| build and all 19 tests with yakbd 0.10.0 (`tst_document::schemaVersions` follows 0.7; `tst_problems` takes `windows.langIdMissing` and `windows.keyNameShared`; `tst_cli::touchTargets` names kmc on a failed Keyman package) | Linux (Ubuntu 22.04 container) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [48339648207](https://github.com/yakbd/yakbd-gui/actions/runs/48339648207) (rehearsal) and [48341791561](https://github.com/yakbd/yakbd-gui/actions/runs/48341791561) (attempt 3: Ubuntu's security mirror served 404s to the Linux x86-64 job twice, the macOS job waited for a runner) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.10.0), a build provenance attestation for every file; the AppImage carries yakbd 0.10.0 | the draft release, checked after download | pass |
| the release's `yakbd-gui-setup.exe` installed quietly (exit 0; editor 0.10.0, CLI `yakbd 0.10.0`); the example `macos-option-deadkeys` (refused for Windows with 5 errors) with its Windows kinds accepted in `targets.windows.onLoss` and a `langId`: the editor's `--build` validated it (0 errors), built the DLLs and the installer (3 109 373 bytes); the installer of the same file from the released yakbd 0.10.0 (the same size) installed (exit 0) and 8 rows typed in Notepad as the file says (`ng`, `NG`, Caps Lock letters) | Windows 11 guest | pass |

## Release 0.9.2 (2026-12-09)

Bundled yakbd 0.9.0 and the spec 0.6 copies at kbl-spec v0.6.0 (format 0.6: one more loss kind). The editor follows a
0.6 file's schema like 0.4 and 0.5; it never raises a file to 0.6.

| check | where | result |
|---|---|---|
| the spec 0.6 copies equal kbl-spec v0.6.0 byte for byte and their pins; the pinned `SHA256SUMS` hash of yakbd v0.9.0 | `curl` of the tag's files, `sha256sum` | pass |
| build and all tests (`tst_document::schemaVersions` follows 0.6) on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [48207390824](https://github.com/yakbd/yakbd-gui/actions/runs/48207390824) (rehearsal) and [48209013061](https://github.com/yakbd/yakbd-gui/actions/runs/48209013061) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.9.2), a build provenance attestation for every file; the AppImage carries yakbd 0.9.0 | the draft release, checked after download | pass |
| the release's `yakbd-gui-setup.exe` installed quietly (exit 0; editor 0.9.2); its CLI says `yakbd 0.9.0`; `convert` of `kbdus.dll` lists 7 registrations in the report and takes none; with `-langid auto` it takes `0409` "US"; the result written as `.klc` with 2 `klc.importPinsDropped` warnings | Windows 11 guest | pass |

## Release 0.9.1 (2026-12-08)

Bundled yakbd 0.8.1 (its layout installers replace a layout DLL that is in use without a restart) and the spec 0.5
copies at kbl-spec v0.5.1 (the same bytes as v0.5.0). The editor's own code is unchanged.

| check | where | result |
|---|---|---|
| the pinned yakbd 0.8.1 (`SHA256SUMS` hash) and the spec copies at v0.5.1 fetched and compared | `tools/fetch-cli.cmake`, `tools/spec-copies.cmake` in the build container | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [48141177030](https://github.com/yakbd/yakbd-gui/actions/runs/48141177030) (rehearsal) and [48143364830](https://github.com/yakbd/yakbd-gui/actions/runs/48143364830) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.9.1), a build provenance attestation for every file; the AppImage carries yakbd 0.8.1 | the draft release, checked after download | pass |
| the release's `yakbd-gui-setup.exe` installed quietly on a clean system (exit 0; editor 0.9.1, CLI 0.8.1); Build Installer wrote a layout's installer (name "Faroese"), which installed quietly (exit 0); with the layout active (its DLL held by the text input process), an installer built by the editor from the same file with a new `strings.layoutName` ("Faroese Renamed", version 1.0.1) installed quietly with exit 0, no restart asked: the log names the DLL renamed aside and the text input process restarted, and Windows key + Space showed "Faroese Renamed" at once. The taskbar indicator button's accessible name still said "Faroese" | Windows 11 guest, 1600x900 | pass |

## Release 0.9.0 (2026-12-08)

The Windows Target page's Taskbar icon section and formats 0.4 and 0.5; bundled yakbd 0.8.0, spec 0.5 copies at
kbl-spec v0.5.0.

| check | where | result |
|---|---|---|
| Linux build and all 20 tests with yakbd 0.8.0 (`tst_icon`: choosing a PNG raises a 0.4 file to 0.5, an `.ico` is kept byte for byte, a CLI error changes nothing; `tst_cli`: validate and installer of a 0.5 file) | Ubuntu 22.04 and 24.04 containers, Qt 6.12.1 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64, `tst_cli` included) and macOS; packages self-tested; rehearsals first (the first failed only `tst_contrast::taskbarIconSection` on ARM64 Linux: Ubuntu 24.04 draws subpixel text, whose colour fringes the palette share counted; the test now grabs with grey antialiasing) | Packages runs [48108305247](https://github.com/yakbd/yakbd-gui/actions/runs/48108305247) (rehearsal, failed), [48112232390](https://github.com/yakbd/yakbd-gui/actions/runs/48112232390) (rehearsal) and [48114853236](https://github.com/yakbd/yakbd-gui/actions/runs/48114853236) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.9.0), a build provenance attestation for every file | the draft release, checked after download | pass |
| the release's `yakbd-gui-setup.exe` installed quietly on a clean system (exit 0; editor 0.9.0, CLI 0.8.0); a 0.4 layout opened at Windows Target › Taskbar icon; Choose… took a 128 px PNG through the native dialog (preview, "now format 0.5"); Ctrl+S saved `kbl` 0.5, the 0.5 `$schema` and `indicatorIcon`; Build Installer wrote the layout's installer, which installed quietly (exit 0) and wrote `HKCU\...\CTF\LayoutIcon\0409\a0000409` (`IconFile` `%SystemRoot%\system32\kbdusfo.dll`, `IconIndex` 0); after an explorer restart the indicator showed the layout's icon | Windows 11 guest, 1600x900 | pass |

## Release 0.8.0 (2026-12-08)

The mouse wheel never changes a dropdown, number box, slider or tab row; the JSON page's addresses, drawn
indentation, comma on Enter and pending-change marks. Bundled yakbd 0.7.2 and the spec copies are unchanged.

| check | where | result |
|---|---|---|
| Linux build and all 19 tests (`tst_wheel`: the wheel scrolls past dropdowns, spin boxes, sliders and tab bars, an open dropdown list still scrolls; `tst_forms`: the JSON page, including a removed line's mark exactly one text line tall with a font whose line spacing is not whole) | Ubuntu container, Qt 6.12.1 | pass |
| `tst_wheel` with `-platform windows` and `-platform offscreen`; `tst_jsontree` and `tst_forms` with `-platform windows` | Windows 11 guest (cross-built test build) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [47956466636](https://github.com/yakbd/yakbd-gui/actions/runs/47956466636) (rehearsal) and [47958322664](https://github.com/yakbd/yakbd-gui/actions/runs/47958322664) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.8.0), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.7.2 | the draft release, checked after download | pass |
| the release's `yakbd-gui-setup.exe` installed quietly on a clean system (exit 0; editor 0.8.0, CLI 0.7.2); a layout opened; on the JSON page the address `metadata` typed, then through the VM keyboard a value changed (yellow, `~`, the old value struck through after it), a member typed and Enter pressed (its comma added; green, `+`) and a member line deleted (a red struck-through line, `−`, not in the text); five mouse-wheel notches over the Problems panel's Target dropdown leave it at Windows, while the same notches over the JSON text scroll it | Windows 11 guest, 1600x900 | pass |

## Release 0.7.2 (2026-12-03)

Only the bundled yakbd (0.7.2), the spec copies (kbl-spec v0.4.8, same bytes) and a line of `docs/targets.md`
changed; the editor's own code is that of 0.7.1, so the Windows guest checks of 0.7.1 stand.

| check | where | result |
|---|---|---|
| Linux build and all 18 tests with yakbd 0.7.2 (the release) and the kbl-spec v0.4.8 copies (same bytes) | Ubuntu container, Qt 6.12.1 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [47024978079](https://github.com/yakbd/yakbd-gui/actions/runs/47024978079) (rehearsal) and [47027529507](https://github.com/yakbd/yakbd-gui/actions/runs/47027529507) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.7.2), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.7.2 | the draft release, checked after download | pass |

## Release 0.7.1 (2026-12-03)

| check | where | result |
|---|---|---|
| Linux build and all 18 tests with yakbd 0.7.1 (the release) and the kbl-spec v0.4.7 copies (same bytes) | Ubuntu container, Qt 6.12.1 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [47010646099](https://github.com/yakbd/yakbd-gui/actions/runs/47010646099) (rehearsal) and [47012509410](https://github.com/yakbd/yakbd-gui/actions/runs/47012509410) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.7.1), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.7.1 (rehearsal) | the draft release, checked after download | pass |
| the draft's `yakbd-gui-setup.exe` installed quietly (exit 0; editor and CLI 0.7.1); Windows' own Danish layout DLL opened in the editor: Problems lists one error, `installer.dllNameTaken` on `targets.windows.dllName` `kbdda`; with that row current the panel offers "Fix: Set dllName"; after the Fix Problems reads "No problems. The layout builds for Windows."; the same import with the installed CLI: 0 warnings, `validate -target windows` exits 1 with that one error | Windows 11 guest, 1600x900 | pass |

## Release 0.7.0 (2026-12-03)

| check | where | result |
|---|---|---|
| Linux build and all 18 tests with yakbd 0.7.0 (the release), among them `tst_mainwindow::problemsPanelKeepsItsHeight` | Ubuntu container, Qt 6.12.1 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first | Packages runs [46968384213](https://github.com/yakbd/yakbd-gui/actions/runs/46968384213) (rehearsal) and [47003763910](https://github.com/yakbd/yakbd-gui/actions/runs/47003763910) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.7.0), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.7.0 | the draft release, checked after download | pass |
| the draft's `yakbd-gui-setup.exe` installed quietly (exit 0; editor and CLI 0.7.0); Windows' own Danish layout DLL opened in the editor: its import (language from the registry) and `yakbd validate -target windows` report no error or warning, Problems reads "No problems. The layout builds for Windows."; the same import with the installed CLI: 0 warnings, `validate -target windows` 0 warnings | Windows 11 guest, 1600x900 | pass |

## Release 0.6.2 (2026-12-01)

| check | where | result |
|---|---|---|
| Linux build and all 18 tests with yakbd 0.6.2 (the release), among them `tst_document::fixFromReportDetail` and `tst_problems::fixSharedKeyName` | Ubuntu container, Qt 6.12.1 | pass |
| two layouts imported by yakbd 0.6.0 (names on `NumLock` and `scE045`): yakbd 0.6.2 reports `kbl.keyNameShared` with its repair; the editor's Fix ("Move NumLock/name to Pause/name, move scE045/name to NumLock/name, remove scE045") is one undo step and changes only those members; then `yakbd validate -target windows` finds no error and `yakbd installer` builds the setup | Linux, the editor's document code with yakbd 0.6.2 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal first (its macOS job waited for a runner that never came and passed when run again) | Packages runs [46644116400](https://github.com/yakbd/yakbd-gui/actions/runs/46644116400) (rehearsal) and [46648830084](https://github.com/yakbd/yakbd-gui/actions/runs/46648830084) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.6.2), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.6.2 | the draft release, checked after download | pass |

## Release 0.6.1 (2026-12-01)

| check | where | result |
|---|---|---|
| Linux build and all 18 tests with yakbd 0.6.1 (the release) | Ubuntu container, Qt 6.12.1, and the Linux workflow run [46635020863](https://github.com/yakbd/yakbd-gui/actions/runs/46635020863) | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested | Packages run [46636366998](https://github.com/yakbd/yakbd-gui/actions/runs/46636366998) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.6.1), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.6.1; `yakbd version -check -product editor` sees 0.6.1 as newer than 0.6.0 once published | the draft release, checked after download | pass |
| Keyboard page: the volume keys above Print Screen-Pause, the number pad's extra keys above the pad, the other keys in groups below, light and dark | Windows 11 guest, 150 %, and Linux screen grabs | pass |

## Release 0.6.0 (2026-12-01)

| check | where | result |
|---|---|---|
| Linux build and all 18 tests with yakbd 0.6.0 (the rehearsal build, then the release) | Ubuntu container, Qt 6.12.1 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; rehearsals first. The first rehearsal failed on Windows only: `tst_touch::narrowPutsThePanelBelow` still expected the touch key panel's old fixed cap of 360 although the panel is now never narrower than its fields (wider under the Windows style); the test was corrected. The release run's Linux x86-64 packaging failed once on a download from GitHub (HTTP 618) and passed when the job was run again; the packaging script now retries downloads | Packages runs [46611933737](https://github.com/yakbd/yakbd-gui/actions/runs/46611933737) (rehearsal 1, failed), [46614465729](https://github.com/yakbd/yakbd-gui/actions/runs/46614465729) (rehearsal 2) and [46616305149](https://github.com/yakbd/yakbd-gui/actions/runs/46616305149) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.6.0), a build provenance attestation for every file (`--signer-workflow` the release workflow); the x86-64 AppImage bundles yakbd 0.6.0 | the draft release, checked after download | pass |
| the released editor 0.5.2 with `YAKBD_UPDATE_URL` on a local copy of the 0.6.0 draft's `release.json`: its bar says 0.6.0 is available (0.5.2's bar only opens the release page; Download and install starts with 0.6.0) | Windows 11 guest, 150 % | pass |
| `0.6.0-rehearsal.2` (the rehearsal's setup) installed `/quiet` over 0.5.2; that editor started **unelevated** (through Explorer, Medium integrity level) found the 0.6.0 draft on the local server: Download and install wrote the draft's `yakbd-gui-setup.exe` byte for byte into Downloads with the download mark (ZoneId=3); Install now closed the editor and started the setup through the shell; with the editor opened again the wizard said "Close YAKBD Editor to continue." (Retry asked again while it was open); after closing it, Retry went on: Windows showed a SmartScreen prompt for the setup's elevated copy (offline guest: "SmartScreen can't be reached right now", answered Run), then the permission prompt (answered Yes); finish page, exit 0, version 0.6.0, the editor's files replaced, no file left for a restart | Windows 11 guest, 150 %, offline | pass |
| FaroeseCoder with `keyboardType {"type":4}`: Problems shows the error and **Fix: Add subType 0**; after Fix and Validate no schema problem; the saved file has `{"type":4,"subType":0}` and `yakbd validate -target windows` finds it valid. With `keyboardType {}`: **Fix: Remove the empty keyboardType**, saved file without `keyboardType`, valid. Without `keyboardType`, typing 4 into the Windows page's keyboard type field and leaving it writes `{"type":4,"subType":0}` | Windows 11 guest, 150 %, the 0.6.0 draft | pass |
| a file without `registration.langId`: `yakbd validate -target windows` exits 0 with `installer.supplies`; the editor's Problems lists that warning; `--build` writes the installer (not blocked) | Windows 11 guest, the 0.6.0 draft | pass |
| Keyboard page with Show all keys on (F13-F24, navigation keys, number pad) and the character picker window beside it, light and dark; the update bar of the installed editor (Download and install, Dismiss) light and dark for the docs | Windows 11 guest, 150 %, screen grabs | pass |
| Build Installer on a fresh profile starts in Downloads (not the install folder `C:\Program Files\YAKBD\Editor`); after one build (saved with the dialog's default name) the editor keeps `outputFolders\installer` = that folder | Windows 11 guest, 150 %, the 0.6.0 draft | pass |
| `yakbd version -check -json -product editor` against the real `releases/latest/download/release.json` once published: 0.6.0 not newer, 0.5.2 newer | Linux | pass |

Not checked on Windows: that the dialog starts in a different folder chosen in the previous build (the test harness
could not type a path into the native save dialog; `tst_problems::installerFolder` checks it on Linux with a real
build). Not checked: the macOS disk image opened by Install now; an online SmartScreen prompt ("Windows protected
your PC"); the AppImage starting the next AppImage.

## Release 0.5.2 (2026-12-01)

| check | where | result |
|---|---|---|
| Linux build and all 16 tests with the released yakbd 0.5.2 | Ubuntu container, Qt 6.12.1 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal (`0.5.2-rehearsal.1`) first | Packages runs [46553577683](https://github.com/yakbd/yakbd-gui/actions/runs/46553577683) (rehearsal) and [46593282824](https://github.com/yakbd/yakbd-gui/actions/runs/46593282824) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.5.2), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.5.2 | the draft release, checked after download | pass |
| `yakbd version -check -json -product editor -current 0.5.2` against the real `releases/latest/download/release.json` once published: not newer (0.5.1: newer) | Linux | pass |
| the system-wide default key `HKEY_LOCAL_MACHINE\Software\YAKBD\YAKBD Editor` can be created right after a layout uninstall on a machine without `HKLM\Software\YAKBD` (layout installers of yakbd 0.5.2; with 0.5.1 it failed until a restart) | Windows 11 guest | pass |

Not checked: the editor setup on a Windows guest (this release changes only the bundled CLI).

## Release 0.5.1 (2026-11-30)

| check | where | result |
|---|---|---|
| Linux build and all 16 tests with the released yakbd 0.5.1 | Ubuntu container, Qt 6.12.1 | pass |
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal (`0.5.1-rehearsal.1`) first | Packages runs [46536505799](https://github.com/yakbd/yakbd-gui/actions/runs/46536505799) (rehearsal) and [46538129532](https://github.com/yakbd/yakbd-gui/actions/runs/46538129532) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.5.1), a build provenance attestation for every file; the x86-64 AppImage bundles yakbd 0.5.1 | the draft release, checked after download | pass |
| `yakbd version -check -json -product editor -current 0.5.1` against the real `releases/latest/download/release.json` once published: not newer | Linux | pass |

Not checked: the setup on a Windows guest (this release changes only the bundled CLI).

## Release 0.5.0 (2026-11-30)

| check | where | result |
|---|---|---|
| build and all tests on Linux (x86-64, ARM64), Windows (x64, ARM64) and macOS; packages self-tested; a rehearsal (`0.5.0-rehearsal.1`) first, the first release run that collects both AppImages | Packages runs [46375820316](https://github.com/yakbd/yakbd-gui/actions/runs/46375820316) (rehearsal) and [46377228671](https://github.com/yakbd/yakbd-gui/actions/runs/46377228671) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (version 0.5.0, both AppImages listed), a build provenance attestation for every file; `yakbd-gui-aarch64.AppImage` is an aarch64 ELF | the draft release, checked after download | pass |
| the draft's `yakbd-gui-setup.exe` at 150 %: `/quiet` install with yakbd 0.5.0, the installed editor's `--self-test`, the Windows language id field of a file with `0438` showing "Faroese (Faroe Islands)" in light and dark, uninstall | Windows 11 guest, screen grabs | pass |
| `yakbd version -check -json -product editor -current 0.5.0` against the real `releases/latest/download/release.json` once published: not newer | Linux | pass |

Not checked yet: the open list of the language id field in a Windows grab (the key press in the test opened the File menu instead).

## Release 0.4.0 (2026-11-30)

| check | where | result |
|---|---|---|
| build and all tests on Linux, Windows (x64, ARM64) and macOS; packages self-tested; `yakbd-gui-setup.exe` installed and self-tested on x64 and ARM64 runners; a rehearsal (`0.4.0-rehearsal.1`) first, whose macOS run found the Preferences shortcut test order (fixed before the release) | Packages runs [46336800565](https://github.com/yakbd/yakbd-gui/actions/runs/46336800565) (rehearsal) and [46337788137](https://github.com/yakbd/yakbd-gui/actions/runs/46337788137) | pass |
| the draft's files: `SHA256SUMS`, `release.json` (product `yakbd-gui`, version 0.4.0, every file but `SHA256SUMS` and itself), a build provenance attestation for every file | the draft release, checked after download | pass |
| the draft's `yakbd-gui-setup.exe`: the wizard's update note absent when `release.json` names 0.4.0 (a copy of the release's own) and shown with Download for 0.4.1; `/quiet` install; the installed editor's `--self-test` with the bundled yakbd 0.4.0; the editor's own check: "up to date" for 0.4.0, the bar for 0.4.1, light and dark | Windows 11 guest, `release.json` served on 127.0.0.1 | pass |
| `yakbd version -check -json -product editor -current 0.4.0` against the real `releases/latest/download/release.json` once published: not newer | Linux | pass |

## Linux ARM64 AppImage (development build, 2026-11-30)

| check | where | result |
|---|---|---|
| `yakbd-gui-aarch64.AppImage` built natively (Qt `linux_gcc_arm64` 6.12.1, Ubuntu 24.04 container on `ubuntu-24.04-arm`) with yakbd 0.4.0 `linux-arm64` inside: all tests, every Qt library from inside the package (ldd), the package's glibc floor (2.38), the AppImage's ELF header and both binaries aarch64, `--self-test` of the extracted AppImage (`YAKBD Editor 0.4.0-dev`, the bundled yakbd validates the saved file); the x86-64 AppImage from the same run unchanged | Packages run [46355022149](https://github.com/yakbd/yakbd-gui/actions/runs/46355022149) (`platforms=linux`, no release) | pass |
| the release job's collection and `release.json` with both AppImages (`go run ./tools/release -manifest` of yakbd-cli 0.4.0 over the run's files) | Linux, by hand | pass |

Not checked yet on ARM64: the distribution and desktop checks (`tools/distro-check.sh`, `tools/desktop-check.sh` run
the x86-64 AppImage), a real ARM64 desktop (Raspberry Pi, ARM laptops), and the draft release itself (the first
release with the file makes it). The 0.5.0 release has it (above).

## Navigation pane, layer tabs, Open filter (development build, 2026-11-30)

| check | where | result |
|---|---|---|
| the navigation pane after light/dark switches (View › Appearance and the Windows app mode while Appearance is System): before, the list kept the palette it started with (white text on a grey band in light mode after starting dark); now dark text on the window's surface in light mode, light text in dark, no band; `tst_winshell` (WinUI3Style) and `tst_mainwindow` check the list's palette after each switch | Windows 11 guest: start-up grabs at 100 % and 150 % (Windows light, dark and both mixed app/system modes x Appearance System, Light, Dark), the switches at 150 % (the old behaviour reproduced at 100 %); Linux (Ubuntu 22.04 container) | pass |
| the layer tabs (Keyboard and Touch Layout) without the `Layer` label and as wide as their text plus 12 px each side (WinUI SelectorBar item padding), never elided; keyboard access and accessible names unchanged (`tst_keyboard`, `tst_touch`, `tst_a11y`, the UI Automation smoke) | Windows 11 guest at 100 % and 150 %; Linux | pass |
| the Open dialog's default filter shows any `.json` (a browser saves a second download as `Name.kbl (1).json`), which opens as a layout | Linux (`tst_mainwindow`) | pass |

## Not verified yet

- **macOS, by a person**: the "Open Anyway" flow for the unsigned app; everyday use with a trackpad and the
  system's accessibility settings. The application menu, the native open panel, ⌘ shortcuts and the live
  light/dark switch ran on a GitHub macOS runner (above), not on a person's Mac.
- **Linux**: a real KDE Plasma or GNOME session (the checks above ran in containers: X11 under Xvfb, headless
  Wayland compositors, a portal started by hand); GNOME on Wayland; Flatpak; the ARM64 AppImage beyond CI (above).
- **Windows**: the Start-menu shortcut (it comes with yakbd-cli 0.1.0-preview.3); live light/dark switching while
  the editor runs beyond the navigation pane and the main window (above); x86 Windows, where the setup installs the CLI only.
- **Accessibility** beyond keyboard navigation and accessible names (no screen-reader run).
