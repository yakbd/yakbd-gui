# src/ui/: the editor's widgets (Qt Widgets)

Static library `kblui`, linked into the app and the widget tests. `MainWindow` owns every action (defined once:
menus, buttons and shortcuts use the same QAction), the menus (File › Import: one `import_<format>` action per format
the CLI reads, `importFile`; a QMK keymap.json asks for its board and host first, `importKeymap`; File › Export: one
`export_<format>` action per added format, `Cli::exportFormats`; Layout › Target: the added build targets;
`addTargetAction`, also the `addTargetButton` under the list, and `removeTargetAction`, both through the Asker), the
navigation list and the page stack (`registerPages()`: one `addPage` line per page, each page created on first show;
one page per output member, its row hidden while the file does not add it, `pageShown`/`syncPages`), the `navigate(pointer)` router,
the unsaved-changes guard and the status bar; `problemspanel.*` is the Problems panel (the Layout menu's actions live
in `MainWindow`; Message wraps, Kind/Location/From sized to their text, every cell's tooltip its whole text; its
height is remembered, `AppSettings::problemsHeight`; on the editor's own note its Fix button triggers the note's
action, `setNoteAction`: after a DLL import whose registry candidates name several languages, `langIdAutoAction`
imports the DLL again with `-langid auto`, through the unsaved-changes guard when the import was edited, after a
running check, once per DLL); `updatebar.*` is the bar above the content that shows what the update check found
(Download and install with its progress and Cancel, Install now or Start the new version, Show in folder, Open
release page, Dismiss, Close); `settingswindow.*` is Preferences (macOS: Settings), a non-modal window that applies at once.
`charpicker.*` is the character picker, a non-modal tool window owned by `MainWindow`: `CharPicker::row`/`button`
put its button after a field's label (`<field>Picker`, shown and hidden with the field) and mark the field (`attach`); a pick goes into the marked
field that had the focus last, through the field's own commit (`editingFinished`), so it is one undo step.
`pages/`: `KeyboardPage` (+ `KeyPanel`), `TouchPage` (+ `TouchKeyPanel`), `DeadKeysPage`, `JsonPage` (its editor `JsonEdit`, below) and one
`FormPage` per form page (headings, notes and pointers in `FormPage::create`; members a page shows in a section of
its own are left out of its generated fields and the section is added with `addSection`: the Windows page's
`IndicatorIconSection`, `iconsection.*`, the taskbar icon; the QMK and Host Layout pages' `BoardSection`, `boardsection.*`,
the fills from files, at the top; `addFooter`: the Remove Target… button of an output's page); `forms/schemaform.*` builds forms
from the bundled schemas; `views/`: `KeyDeck` (painted keys, selection, arrow keys, accessibility) with
`KeyDeckView` (hardware) and `TouchDeckView` (touch rows). `platform*.cpp`: the style per OS, and on Windows the
QWindowKit title bar (`titlebar.*`) with Mica; `icons.*`: Fluent System Icons tinted with the palette; `ui.h`: the
font roles and small shared widgets.

## Gotchas

- The mouse wheel never changes a value: `wheelguard.*` (installed once in `main.cpp`) passes a wheel over a dropdown,
  spin box, slider (not a scroll bar) or tab bar on to the scroll area under it and takes their `Qt::WheelFocus`; add
  no per-widget wheel code (`tst_wheel`).
- Pages outlive documents: read the document again on `changed`, `loadedChanged` and `filePathChanged` (an empty undo
  stack there means another document: start from its first layer, nothing selected).
- Every dialog goes through the `Asker` seam (`asker.h`): `open()` and signals, never `exec()` or the static
  `QFileDialog`/`QMessageBox` helpers, so an unattended run never hangs and tests answer with a fake `Asker`.
- Text fields commit on Enter or focus loss as one undo step; a pending edit is committed to the key or field it was
  typed for before the selection, layer or place changes.
- Colours come from the palette only (high contrast, dark mode); severity is a shape, not a colour alone. Under Mica
  (Windows) the window's own Window brush is transparent: read the application palette for the colour it shows.
- The only style sheet is the Mica one (`platform_win.cpp`): it clears the window's own background. A transparent
  Window brush in the window's palette instead reaches every child (keys and selected tabs turn black), and
  WinUI3Style overrides palettes set on the panes. The sheet puts every widget under `QStyleSheetStyle`, whose header
  layout cuts WinUI3Style's labels, hence its `QHeaderView::section` padding rule; add no other style sheets.
- The navigation list (`winuiNavigationView`) is not refreshed by WinUI3Style on a light/dark switch while QWindowKit
  owns the backdrop: `MainWindow` hands it the application palette after each change (otherwise white text on the
  light window); its viewport paints no fill. Tab rows that pick what a page shows are `ui::SelectorTabs` (WinUI
  SelectorBar widths: text in the bar's own font, set on the bar, plus 12 px a side), without a label before them; a resize
  runs QTabBar's layout twice so that the selected last tab ends at the scroll buttons (one pass leaves a gap under
  styles with a tear indicator, WinUI3Style).
- Scroll areas are `Qt::NoFocus` and pages set no focus proxy; `MainWindow::orderTabs` sets the Tab order (update bar,
  empty state or navigation, page, Problems panel); call it again when widgets are added later. A page that can be
  taller than a small window scrolls (Keyboard, Touch Layout, forms) and keeps the selected key in view; so does
  Preferences, which `placeOver` sizes and places within the main window's screen (frame included) before it shows.
- The key panel and the touch key panel scroll vertically only, so they must be as wide as their content's minimum:
  each returns it from `minimumSizeHint()` (`ui::scrollAreaMinimumWidth`) and its page's `fitPanel()` keeps the panel
  box at least that wide (on resize, font or style change, another key); the keys beside it scroll instead.
  `tst_charpicker::nothingClippedAtTheRight` checks that no field or button is cut off, also with larger fonts.
- Deck geometry is physical and never mirrored right to left. Touch deck keys are places ("Row R key I"), not key ids
  (one key may sit in several places).
- `JsonEdit` (the JSON page's editor) holds lines without leading white space; indentation and the pending changes
  are drawn, never text: its `QPlainTextDocumentLayout` subclass moves each block's `QTextLine`s (x = depth, y = room
  for ghost lines) after the base layout placed them, so the cursor, hit testing and the text undo stack stay Qt's
  own (block formats would enter the undo stack; `QPlainTextEdit` ignores block margins). A key, Enter or Paste that
  could leave a line starting with white space removes it in the same edit block (context-menu Delete, drag-move and
  input methods do not; such a space is harmless text). Its green/yellow/red line tints are the
  one exception to palette-only colours: a fixed hue mixed into Base, off under high contrast (`setTinted(false)`,
  `tst_contrast`), where the gutter marks (+ ~ −) and the strikethrough carry the meaning.
- `objectName`s and accessible names are the tests' contract (`tests/tst_*`, `tests/windows/uia-smoke.ps1`): rename
  them together.
- An icon is `ui::icon("<name>")` from `resources/icons/fluent/<name>.svg`; add only SVGs the editor uses (NOTICE).
- `resources/schema/<version>/kbl.schema.json` (the bytes yakbd-cli embeds) and `kbl.known-values.json`, one
  folder per format the editor reads (`tools/spec-pins.cmake` `KBL_SPEC_VERSIONS`), are copies of the spec's files at the reference in `tools/spec-pins.cmake` (a kbl-spec main commit until the
  release tag) (ctest `spec-copies` checks their SHA-256;
  `cmake -DFETCH=ON -P tools/spec-copies.cmake` compares them with the spec); replace them from `yakbd/kbl-spec`
  and update the pins, never edit them by hand.
- A form field the known-values file names a list for is an editable `QComboBox` (objectName = the pointer; its
  line edit `<pointer>#text`, the label under it `<pointer>#knownLabel`); items show "value — label", the line edit
  holds the value. Closed (`enum`) fields keep their values and show the labels.
- File dialogs start at `AppSettings::startFolder`: Open at the last folder, each output dialog (Save As, Build,
  Build Installer) at its own last folder, else Downloads, never the application's folder. `DialogAsker::saveFile`
  hands the folder to the dialog itself (the native Windows dialog uses only the file name of a selected path).
- User-visible text names menus and pages as they appear (`Layout › Target`); the site's editor pages and
  `docs/targets.md` quote them, so a rename updates those too.
- `IndicatorIconSection` (Windows › Taskbar icon) converts nothing: it runs `yakbd icon <file> -json` in a
  QProcess of its own (not `Cli::start`, which a running check would refuse), stores the base64 in one undo step, and hands the tool's warnings to `ReportModel::setToolEntries` while the file
  holds that icon. Its preview is the second exception to palette-only colours (fixed light and dark taskbar
  swatches, `tst_contrast`) and the one Windows fact the editor holds: `previewFrame`, the frame Windows draws at
  each scaling, from the guest measurements in kbl-spec `targets/windows.md` §2.2 (`tst_icon` has the measured rows).
