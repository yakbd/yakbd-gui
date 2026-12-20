# Clean-room record

The editor is a graphical shell for the `.kbl.json` format. It knows the format and nothing about Windows: every
Windows decision (virtual keys, scan-code flags, DLL tables, installers) is made by the `yakbd` command-line tool,
which the editor runs. This file records what the editor's authors read.

## Sources read

| source | what was used |
|---|---|
| [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) at `ba415d5` | SPEC.md (the format: bindings, layers, modifiers, dead keys, the Caps Lock fallback of §9.3, the loss report of §17, Appendix A position names and CLDR's implied forms), `schema/0.1/kbl.schema.json` (copied to `resources/schema/0.1/`, read at run time for the generated forms), `targets/windows.md` §1 (which field overrides which default rule, used only to point a `windowsDefault.*` report entry of yakbd 0.1.0-preview.1 at its field), the examples (copied to `tests/data/`) |
| [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) branch `spec-0.2` at `886856b` | SPEC.md §1.1 (format versions: which members need 0.2, how a tool raises and lowers `kbl` and `$schema`), `schema/0.2/kbl.schema.json` (copied to `resources/schema/0.2/` for the forms of `targets.macos` and `targets.xkb`), `targets/xkb.md` §5 (what the XKB build writes, for the wording of the page and menus only), the two 0.2 examples (copied to `tests/data/`) |
| [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) branch `spec-0.3` at `8573ec2` | SPEC.md §1.1 (which members, kinds and provenance formats need 0.3), §8, §9.4, §11, §12 and §14.4 (keys, touch layer sets, implied keys, the geometry of rows, the derived device class, gestures, key-cap text: drawn and edited by the Touch Layout page), `schema/0.3/kbl.schema.json` (copied to `resources/schema/0.3/` for the forms of the Android, iOS, ChromeOS and Keyman targets), the two touch examples (copied to `tests/data/`) |
| [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) for 0.4.1 (the reference in `tools/spec-pins.cmake`) | `schema/0.4/kbl.known-values.json` (copied unchanged to `resources/schema/0.4/`: the lists of known values the forms offer, keyed by schema pointer), D285 (open and closed fields, the editable list), D286 (what a DLL import reports about the Windows language), `targets/windows-install.md` §6.1 (that an installer without `registration.langId` chooses the language on the machine, for the wording of the import note only) |
| [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) at `v0.5.0` (format 0.5) | SPEC.md §1.1 (0.5 adds `targets.windows.indicatorIcon`; a file with it is 0.5), `schema/0.5/kbl.schema.json` and `kbl.known-values.json` (copied unchanged to `resources/schema/0.5/`), `targets/windows.md` §2.2 (what the icon is, the frame Windows takes at each display scaling, measured on a Windows 11 guest: the preview's frame choice and its 16/20/24/32 px sizes; the taskbar button of 44 × 48 px at 100 %), `targets/windows-install.md` §7.2 (that the icon shows for the installing user after signing out and in, and that Microsoft does not document it: the section's note) |
| [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `v0.8.0` | `docs/commands.md` (`yakbd icon`, its `-json` output and diagnostics), `docs/installer.md` §2.6 (the two placements, for the wording of their help lines only); the command run as a black box |
| [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `main` (`19b0884`) | `docs/commands.md` and `docs/dll-import.md` §2 (`convert -langid auto`: what it takes and when, for the note's Fix and its wording), `docs/report-file.md` (`detail.registry` of `dll.registrationMissing` and `dll.registration`, `auto`); the command run as a black box |
| [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `main` (`da541de`), [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) at `d282f45` | `docs/qmk.md`, `docs/kanata.md`, `docs/via.md`, `docs/dof-akl.md`, `targets -json` and the flags of `pin`/`convert` (the fills, exports and imports of format 0.8); `schema/0.8` (bundled); the commands run as a black box |
| [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) at `v0.12.1` (format 0.12), [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `v0.12.0` | SPEC.md §1.1 and §16 (format 0.12 only; an output is built only when the file adds its member of `targets`; the 17 members; what moved: `hostLayout`, `targets.via`, `targets.windows.keys.<p>.name`, `targets.dof.year`/`link`), `schema/0.12/kbl.schema.json` and `kbl.known-values.json` (copied unchanged to `resources/schema/0.12/`), `examples/*.kbl.json` (copied to `tests/data/`); the CLI's `targets -json` (format 2), `convert -from <format>`, the folder of `<layout>.kbl.json` files a source of several layouts gives, the `target.notAdded` refusal and the `kbl.version` message at `/kbl`, all run as a black box |
| [`yakbd/kbl-spec`](https://github.com/yakbd/kbl-spec) for format 0.13 (the reference in `tools/spec-pins.cmake`), [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `main` | SPEC.md §1.1 (0.13 = 0.12 with `targets.keyd`; a 0.12 file that adds keyd becomes 0.13 by its `kbl` and `$schema`) and §16.20 (`targets.keyd`), `targets/keyd.md` and `coverage/keyd.md` (for the docs' wording of the build and the import), `schema/0.13/kbl.schema.json` and `kbl.known-values.json` (copied unchanged to `resources/schema/0.13/`), `examples/keyd-latin-deadkey.kbl.json` (copied to `tests/data/`); the CLI's `targets -json` entry for keyd, `compile`/`installer -target keyd`, `convert -from keyd` and its report kinds, all run as a black box. `tests/data/keyd-snippet` is the editor's own |
| [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `main` (after its 0.2 release) | `docs/commands.md`, `docs/android.md`, `docs/ios.md`, `docs/chromeos.md`, `docs/keyman.md` (what each target's build writes, wording of the pages and menus only), the commands' `-h` output (read at run time for a build's output kind and file suffix), `model/version.go` (to check that the editor's version rule matches the tool's) |
| [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `main` (before its 0.2 release) | `docs/targets.md` (the `-target` flag, and the exit code 2 for an unknown target or a command a target lacks, which the editor uses to ask which targets the tool has), `docs/macos.md`, the commands' `-h` output (the installer's default file name, read for its suffix) |
| [`yakbd/yakbd-cli`](https://github.com/yakbd/yakbd-cli) at `v0.1.0-preview.1` and `v0.1.0-preview.2` | README, `docs/report-file.md` (the report contract), `docs/installer-cli.md` §12 (the bundled installer), the commands' `-h` output, and the released binaries run as black boxes |
| Qt documentation (doc.qt.io, 6.12) and Qt's public source repository `qt/qtdeclarative` (one code search: the role of native menu items), `qt/qtbase` at `v6.12.1` (`src/widgets/widgets/qtabbar.cpp`: how a resize scrolls the tabs next to the tear indicators, for the layer row's last tab) | Qt Widgets, Qt Quick Controls (the former QML UI), dialogs, styles, accessibility, deployment, CMake API |
| [`JulienMaille/WinUI3Style`](https://github.com/JulienMaille/WinUI3Style), [`stdware/qwindowkit`](https://github.com/stdware/qwindowkit), [`microsoft/fluentui-system-icons`](https://github.com/microsoft/fluentui-system-icons) at the commits pinned in `tools/windows-pins.cmake` and NOTICE | their READMEs, examples and build options; WinUI3Style's style keys, dynamic properties and header painting (to keep its labels whole); WinUI3Style's source at its pinned commit and the commits after it (its `themeMode` property and where it takes light or dark from, its popup surface, acrylic re-arm and menu open animation: to set the editor's appearance on it and to explain how a menu's first frames look; LGPL, nothing copied); the icon SVGs (copied unchanged) |
| GitHub releases of CMake, AppImage `appimagetool` and `type2-runtime`, libfuse 3.15.0 | build and packaging tools, pinned by SHA-256; the runtime's LICENSE and libfuse's LGPL-2.1 text copied to `third_party/licenses/`; the runtime's build script read to list the libraries it embeds |
| gnu.org, the Unicode licence | the licence texts in `third_party/licenses/`, unchanged |
| W3C, [UI Events KeyboardEvent code Values](https://www.w3.org/TR/uievents-code/) (read 2026-12-01) | the code names of the Numpad section (NumpadEqual, NumpadComma, NumpadParenLeft/Right and NumpadBackspace "found on the Microsoft Natural Keyboard", NumpadClear, NumpadHash, NumpadStar, the memory keys), the Media keys section (Audio*, Media*, Browser*, Launch*, Eject, Power, Sleep, WakeUp; "these keys do not have a standard location"), Lang1-Lang5, Hiragana, Katakana, Fn, FnLock, and where IntlYen (between = and Backspace) and IntlRo (between / and right Shift) sit: the groups and their order on the Keyboard page |
| Reviews and retailer listings of Microsoft's Natural Ergonomic Keyboard 4000 (a web search, 2026-12-01; e.g. blog.codinghorror.com "Keyboarding: Microsoft Natural Ergonomic 4000") | its four keys above the number pad (=, ( , ) and a Backspace): the line above the Keyboard page's number pad |
| Wikipedia, "Apple keyboards"; Apple support pages "Magic Keyboard with Numeric Keypad" (a web search, 2026-12-01) | that Apple's full-size keyboards have a Clear key in Num Lock's place and an = key on the number pad (the exact place was not found) |
| USB HID Usage Tables 1.5 (usb.org, fetched 2026-12-01) | fetched, but its Keyboard/Keypad page could not be read here as text: nothing used |

## Not read

- The YAKBD reference specification (the clean specification of Windows DLLs, Windows behaviour, installation and
  `.klc` files), its MSKLC observations and its notes on public sources: **not read**. The editor needs none of it.
- No Windows, MSKLC or other keyboard-tool source code, decompiled or otherwise.

## Facts the editor holds

- The keyboard picture draws the file's own `forms` rows, or CLDR's implied `us` or `iso` form as SPEC Appendix A
  translates them, and adds the keys around that block (Tab, Shift, Space and so on) by their W3C `code` names.
  Key widths are ordinary presentation choices, not data.
  Where keys outside the 104/105-key set go is presentation only, chosen to look like a plausible keyboard: the
  volume keys above PrintScreen, ScrollLock and Pause (as on many full-size keyboards; the W3C names no place), the
  number pad's =, (, ) and Backspace on the line above it (the Natural Ergonomic Keyboard 4000), the rest below the
  keyboard grouped by their W3C names. A position named after its scan code (`sc5A`) is only sorted by the number
  in its name; the editor gives it no meaning.
- Which positions are shown as modifiers (Shift, Control, Alt, Meta, Caps Lock by W3C name, and the file's
  `customModifiers`) only changes how a key is drawn.
- The editor never writes a value it computed for a target: "Pin Windows Defaults" (and "Pin macOS Defaults", ...)
  runs `yakbd pin` for the picked target and copies what the tool wrote.
- For each target it holds only words: its name in the menus (Windows, macOS, Linux (XKB)) and the file type of
  its installer or archive in the Save dialog. Which targets and commands exist, and every build decision, come
  from the tool.
- The format version rule (SPEC §1.1) is a format fact: an edit that needs a newer version (0.2 or 0.3) raises
  `kbl`, one that removes the last member of the file's version lowers it to the version it still needs.
- The Touch Layout page draws rows by SPEC §9.4 (widths, stretch, row heights) and labels keys by §14.4 step 2;
  its special-key symbols (⌫, ⏎, ⇧, …) are presentation only. Deriving a touch layout from the hardware layers is
  the tool's rule: the editor runs `yakbd pin` of an on-screen target and copies only `touch` and `keys`.
- Known values (the languages a LANGID stands for, and so on) are the spec's file, read at run time: the editor
  holds no list of its own and no per-field code. After a DLL import whose report has `dll.registrationMissing`
  and a file without `registration.langId`, the Problems panel notes that the Windows language is optional and
  points at the field; the candidates it lists are the ones in the CLI's report.
- For the new targets it holds only words (names, the file types of the Save dialog) and which of them can derive a
  touch layout; a build's output kind, suffix and runtime come from the tool's help.
- The taskbar icon (Windows › Taskbar icon) is the one place the editor holds a Windows fact, for its preview
  only: the frame Windows draws at 100, 125, 150 and 200 % (the spec's guest measurements, `targets/windows.md`
  §2.2) and the size of the taskbar button around it. Making the `.ico`, checking it and every build and install
  decision stay with `yakbd icon` and the other commands; the preview's light and dark taskbar colours are its own.
- QMK, Kanata, VIA, Vial, dof and akl.gg: the editor holds the targets' and formats' words (names, file types,
  suffixes of File › Export, the one line of what each output needs in Add Build Target) and the finger names of the schema's `positions.<id>.finger` enum. It reads
  no QMK, Kanata, VIA, Vial, dof or akl.gg file and no QMK source: the fills run `yakbd pin -board`/`-host` and copy
  back only the filled members (a copy of the file with the target's losses accepted, so that the tool reads the
  picked file); exports run `yakbd convert -to`; importing a `keymap.json` passes its `layout` member to the tool. The test board
  `qmk-board.info.json` and the `tarn-test` .dof and .jsonc files are made up for the tests.
