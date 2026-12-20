# YAKBD Editor

A desktop editor for keyboard layouts in [YAKBD](https://yakbd.github.io/)'s open `.kbl.json` format: see the layout
as a keyboard, layer by layer, change what each key types, edit dead keys and the settings of the outputs it adds,
and build installable layouts with the bundled [`yakbd`](https://github.com/yakbd/yakbd-cli) tool.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/editor-dark.png">
  <img alt="The editor showing a layout on a keyboard, its one added target (Windows) in the left pane under the core pages, with the key panel and the problems panel" src="docs/images/editor-light.png">
</picture>

**Runs on** Windows (x64, ARM64), macOS (Apple silicon and Intel) and Linux (x86-64, ARM64).
**Reads and writes** `.kbl.json` files of formats 0.12 and 0.13: a layout's core (keys, layers, dead keys, touch layers) and
the outputs it adds. Each output is a translation of the core that loses what its platform or format cannot express
and has settings of its own. **Build targets:** Windows, macOS, Linux (XKB, Wayland and X11), Android, iOS, ChromeOS,
Keyman, QMK, Kanata and keyd. **Export:** MSKLC `.klc`, CLDR Keyboard, VIA, Vial, `.dof`, akl.gg and kbdgen. **Import:**
every format the bundled `yakbd` tool reads. Status: before 1.0.

## Download

From the [latest release](https://github.com/yakbd/yakbd-gui/releases/latest):
[`yakbd-gui-setup.exe`](https://github.com/yakbd/yakbd-gui/releases/latest/download/yakbd-gui-setup.exe) for Windows,
[`yakbd-gui.dmg`](https://github.com/yakbd/yakbd-gui/releases/latest/download/yakbd-gui.dmg) for macOS and
[`yakbd-gui-x86_64.AppImage`](https://github.com/yakbd/yakbd-gui/releases/latest/download/yakbd-gui-x86_64.AppImage)
and [`yakbd-gui-aarch64.AppImage`](https://github.com/yakbd/yakbd-gui/releases/latest/download/yakbd-gui-aarch64.AppImage)
(ARM64) for Linux. Each one carries the `yakbd` tool.

## Documentation

- [Installing the editor](https://yakbd.github.io/guide/#the-editor)
- [What the editor does](https://yakbd.github.io/editor/)
- [Building for Windows, macOS and Linux](https://yakbd.github.io/editor/targets)
- [Building the editor from source](https://yakbd.github.io/editor/building)
- [What is verified](https://yakbd.github.io/editor/verified)
- [What's new](https://yakbd.github.io/releases)

## Licence

MIT-0, see [LICENSE](LICENSE). Qt is used under the LGPL v3; third-party material is listed in [NOTICE](NOTICE).
[Contributing](https://yakbd.github.io/contributing) ·
Releases are not code-signed ([why, and how to check a download](https://yakbd.github.io/editor/code-signing-policy)).
