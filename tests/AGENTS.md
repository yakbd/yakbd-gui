# tests/

Qt Test programs, one per part, and `screenshots.sh` + `pngstat` (light and dark shots must exist, not be blank and
differ):

- core, no widgets: `tst_jsontree` (byte-exact JSON), `tst_document` (views and edits), `tst_cli` (the real `yakbd`),
  `tst_appsettings` (appearance fallback);
- widgets, in the real main window: `tst_mainwindow` (menus, shortcuts, appearance, navigation, unsaved guard),
  `tst_icon` (the Windows page's taskbar icon: Choose with the real `yakbd icon`, its undo, warnings, refused types, preview frames against the measured rows, placement, Save, Remove; the CLI cases skip with
  a yakbd before 0.8.0), `tst_forms` (generated forms, the JSON page: addresses, drawn indentation, Enter's comma, copy/paste, pending changes and their speed; Dead Keys), `tst_keyboard` (Keyboard page, key panel, scrolling, the layer tabs against the scroll buttons; its gap case shows only under `-style winui3`),
  `tst_problems` (Problems panel, Layout menu, builds, the import note's Fix with `-langid auto`), `tst_formats`
  (opt-in outputs: Add Build Target and Remove Target, the QMK and Host Layout pages' fills, qmk and kanata builds,
  File › Export of the added formats, File › Import of a keymap.json, .dof and akl.gg .jsonc, Open refusing other
  files, the key panel's finger, the keyd target: adding it raises a 0.12 file to 0.13, its page, build, archive and
  import; its CLI cases skip with a yakbd without the qmk (or keyd) target; `YAKBD_SHOTS=<folder>` also saves window
  shots and the Add Build Target dialog), `tst_touch` (Touch Layout page), `tst_touchkey` (touch key
  panel), `tst_a11y` (names, roles, Tab order, right to left), `tst_contrast` (high-contrast painting),
  `tst_winshell` (style per OS, title bar, icons, the Mica window), `tst_wheel` (own scroll area: the wheel scrolls past dropdowns, spin
  boxes, sliders and tab bars; an open dropdown list still scrolls), `tst_charpicker` (the Unicode names, their
  search and its speed, the picker window inserting into the key panel), `tst_updates` (the update check and its bar: canned
  answers from a fake yakbd, which is the test program itself started as `version ...` (also `-download`: canned JSON
  Lines, a partial file and a delay for Cancel), on every OS; the real yakbd (with `-download`: a downloaded file)
  against a `release.json` served on 127.0.0.1 where Qt Network is built in, which is for this test only).

Widget tests find widgets by `objectName`, answer dialogs with a fake `Asker` (`MainWindow::setAsker`) and assert
against the document. Run all with
`ctest --test-dir build --output-on-failure`; one with `ctest --test-dir build -R tst_document --output-on-failure`.

- Test data is `data/*.kbl.json`, found through `YAKBD_TESTDATA`; it must stay LF (`.gitattributes`) because save
  tests compare bytes.
- `tst_cli` and the screenshots run the real `yakbd` from `YAKBD_CLI` (the pinned release on Linux x86-64); without
  one `tst_cli` skips (QSKIP), so a green run without a CLI proves less.
- Tests run `offscreen`, which reports no colour scheme: light/dark shots need xcb under Xvfb with
  `QT_QPA_PLATFORMTHEME=gtk3` (`screenshots.sh` does that).
- Windows: `tools/win-build.sh` cross-builds the editor and the test exes on Linux, `tools/win-test-bundle.sh` makes
  a bundle; `windows/run.ps1` runs each exe with `-platform windows` (`tst_appsettings` offscreen) and its own result
  files, the editor checks (self-test, `--build`, the package layout from `package/Editor` with a PATH of Windows
  only: Qt from `qt\`, the style plugin from `qt\plugins\styles\`, `style=winui3`; light/dark grabs, Alt+F menu
  frames, style fallback, high contrast) and `windows/uia-smoke.ps1`, then writes
  `results/summary.txt` (PASS/FAIL/SKIP/INFO lines, counts last).
  `tst_winshell` holds the Windows shell cases (style, title bar, icons); its Windows-only ones skip elsewhere.
- A behaviour that depends on the CLI is asserted against what the CLI itself reports, not against a copied fact.
- `tst_cli` and the widget tests need a CLI that reads formats 0.12 and 0.13 and answers `yakbd targets -json` with every
  target; with an older CLI they fail instead of skipping (another CLI: configure with `-DYAKBD_CLI=<path>`).
