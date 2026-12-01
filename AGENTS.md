# yakbd-gui: agent instructions

The YAKBD desktop editor for `.kbl.json` keyboard layouts: C++ on Qt 6.12 (document model, CLI bridge) with a Qt Widgets
UI (WinUI3Style and QWindowKit on Windows, the native style on macOS, the platform theme's on Linux). It edits the
JSON document and runs the `yakbd` CLI for everything else (validate, convert, pin, compile, installer). It holds no
Windows facts (CLEAN-ROOM.md).

## Commands

    cmake -DPLATFORM=linux_gcc_64 -DDEST=$PWD/../qt -P tools/getqt.cmake   # pinned Qt, no Python, no account
    cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PWD/../qt
    cmake --build build
    ctest --test-dir build --output-on-failure      # unit, widgets, CLI integration, screenshots (Xvfb)
    sh packaging/linux/package.sh build build/cli/yakbd dist   # AppImage + runtime sources
    tools/distro-check.sh dist                      # the AppImage on 5 distributions in Docker/Podman
    tools/desktop-check.sh dist                     # the AppImage on KDE Plasma (X11, portal dialog) and Wayland (weston, KWin)
    tools/targets-check.sh build/yakbd-gui out      # each target end to end against yakbd's own verdict: out/summary.txt
    sh tools/check-doc-links.sh                     # release links: releases/latest; doc links: blob/main (CI checks)
    tools/win-build.sh ../win && tools/win-test-bundle.sh ../win ../bundle   # Windows x64 test build (cross, Docker) and bundle

The build host for Linux x86-64 is Ubuntu 22.04 (`tools/docker/build.Dockerfile`, the same as CI) so that the
binaries run on glibc 2.35 and later; ARM64 builds natively on Ubuntu 24.04 (Qt's ARM64 build needs glibc 2.38;
Qt platform `linux_gcc_arm64`). CMake 3.25+ is needed (Qt 6.12's minimum). Configuring fetches the pinned CLI release
(`tools/cli-pins.cmake`) into `build/cli/` for the tests; pass `-DYAKBD_CLI=/path/to/yakbd` to use another.

## Layout

- `src/jsontree.*`: the order-preserving JSON tree with byte spans. Unedited parts are written back byte for byte;
  an edit rewrites only the edited value (or the container whose members changed, in its own style).
- `src/kbldocument.*`, `src/kbllayout.cpp`, `src/kbltouch.cpp`: the open document, undo/redo (QUndoStack of pointer
  edits), the views the UI reads (layers, keyboard rows, bindings, dead keys; touch sets, rows laid out by SPEC §9.4,
  keys and their gestures). A compound edit (a key with its implied definition, a row with its `rowHeights` entry) is
  one `applyEdits` call, planned with `applyPlanned`/`rollBackPlanned` when a later edit depends on an earlier one.
  With the schema (`setSchema`, done by `MainWindow`) edits leave no partial object: a set that creates an object
  creates its other required members (`SchemaModel::defaultFor`), clearing a required or the last member of an optional
  object removes it, and `fixFor`/`applyFix` repair a file that has one (the Problems panel's Fix button).
  `src/keygeometry.*`: where the Keyboard page draws each position (presentation only): a 104/105-key keyboard on a
  1u grid from the form's rows (ISO or ANSI Enter from the rows' shape), F13-F24 above F1-F12, the navigation block
  and the number pad when the file uses them or Show All Keys is on.
- `src/updatecheck.*`: the update check. The editor uses no network: it runs `yakbd version -check -json -product
  editor -current <its version>` in a process of its own (on start at most once in 24 hours when Preferences allows
  and the editor is a release, or YAKBD_UPDATE_URL is set; Help › Check for Updates… always), keeps the time, what it
  found and a dismissed version in the settings. "Download and install" runs the same command with `-download
  <Downloads folder>` (the CLI downloads and checks the file; the editor reads its JSON Lines, shows the progress,
  deletes the `.part` file on Cancel), then opens the file through the shell (Windows setup, macOS disk image) or
  starts the AppImage, after `MainWindow`'s unsaved-changes guard, and closes (yakbd-cli docs/updates.md
  "Downloading an update"); on Linux only an editor run as an AppImage downloads, any other opens the release page
  (`releasePage`, built from the constant repository). `main.cpp` starts the automatic check, never under `--grab`,
  `--build` or `--no-settings`.
- `src/cli.*`: QProcess runs of `yakbd`; `src/reportmodel.*`: the `-report` JSON (format 1 only);
  `src/schemamodel.*`: forms from the bundled schema (`resources/schema/0.4/`; schema pointers run through `$ref`s)
  and the spec's known values beside it (keyed by where a field is written, `canonical`).
  Targets (`docs/targets.md`): `Cli` asks the CLI which ones it has, their commands, output kind (folder or one
  file) and suffix, with one `yakbd targets -json` (`listedTargets`), and passes `-target <name>` to every command.
- `src/ui/`: the Qt Widgets UI (own AGENTS.md): `MainWindow` (actions, menus, navigation with pages created on first
  show, one `addPage` line each; every dialog goes through the `Asker` seam in `asker.h`, never `exec()`), the pages,
  the painted keyboards, the Problems panel, Preferences, the per-OS look. `src/main.cpp`: the command-line flags
  (`--self-test`, `--build`, `--grab`, ...). `resources/`: schemas, New template, icon (`:/yakbd/...`, in `kblcore`),
  Fluent icons (in `kblui`). `tests/`: own AGENTS.md. `packaging/`, `.github/workflows/`: packages and the release
  (own AGENTS.md). `tools/`: Qt/CLI pins and fetchers, platform checks, `make-icons/`.
- `docs/`: `targets.md`, `touch.md` (the Touch Layout page), `building.md`, `code-signing-policy.md`, `images/`; `VERIFIED.md`: what was checked where,
  with run ids; keep it current when a platform check runs.

## Documentation

- The documentation people read lives on the site, https://yakbd.github.io/ (repo `yakbd/yakbd.github.io`). It
  fetches `docs/targets.md`, `docs/building.md`, `docs/code-signing-policy.md` and `VERIFIED.md` from this repo at
  the commit pinned in its `sources.json`; the editor's overview and install pages are written on the site itself.
- README.md stays a short front door: one paragraph, the screenshot, platforms, download links, 3-6 site links,
  licence. New detail goes into a `docs/` file the site fetches, or onto a site page, not into the README.
- After every release that adds, removes or changes functionality, update the docs as part of that release: the
  files here (README platform line, `docs/*.md`, `VERIFIED.md`) AND the site: re-pin `yakbd-gui` in `sources.json`
  of `yakbd/yakbd.github.io`, update or add the editor and install pages, the What's new entry and the platform
  tags on the landing page. A release is not finished until the site shows it.
- Release notes come from `packaging/RELEASE-NOTES.md` (placeholders `@VERSION@`, `@CLI_VERSION@`, `@CLI_TAG@`):
  a few lines, download names, one line for checksums and attestation; details belong on the site.
- Links to releases are `releases/latest` (downloads `releases/latest/download/<name>`), links to files `blob/main`;
  `tools/check-doc-links.sh` enforces it.

## Rules

- No Python anywhere. Workflows run on push to `main` and `workflow_dispatch` only; Windows and macOS jobs are
  `workflow_dispatch` only (they are slow and use more CI minutes; run them when a check or a release needs them).
  Never poll `gh` in loops.
- Public-ready: no local paths, no names of internal rounds or agents in files or commit messages.
- The editor uses no network and links no Qt Network (the Linux packages strip it): the update check asks the CLI.
- Every Windows decision stays in the CLI. If the editor seems to need a Windows fact, ask the CLI (a report entry,
  a command) instead.
- Each user edit is one undo step; text fields commit on Enter or focus loss, not per keystroke.
- Format 0.4 only (SPEC §1.1): one bundled schema; the editor never changes `kbl` or `$schema` by itself (an
  older file opens and saves as it is and gets the CLI's error). Opening and saving never change bytes.
- Nothing platform-specific in the editor's core: target facts stay in the CLI and the schema (the touch page holds
  only the format's rules).
- No CLAUDE.md: this file and the nested AGENTS.md files are the only agent instructions.
