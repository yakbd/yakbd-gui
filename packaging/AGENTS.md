# packaging/ and the release workflow

`linux/package.sh` (AppImage + runtime sources), `windows/package.ps1` + `windows/make-setup.sh`
(`yakbd-gui-setup.exe`), `macos/package.sh` (`.dmg`), `cli-release.sh` (fetch and check a yakbd-cli release),
`RELEASE-NOTES.md` (the template `.github/workflows/release.yml` fills for the draft release).

- A release is `release.yml` by `workflow_dispatch` with `version` and `cli` (an explicit yakbd-cli tag),
  `platforms=all`; it builds every package, attests them and makes a DRAFT release `v<version>` with
  `RELEASE-NOTES.md` as notes. A person publishes the draft. Then do the docs-after-release step in the root
  AGENTS.md (site re-pin and pages).
- The version is `project(VERSION X.Y.Z)` in CMakeLists.txt, nowhere else. `version` must be `X.Y.Z` (a release;
  published with `--latest`) or `X.Y.Z-rehearsal.N` (a trial run: a pre-release, deleted after); any other suffix is
  refused. Without `version` the packages say `X.Y.Z-dev`.
- Every release carries `release.json`, the update check's manifest (yakbd-cli `docs/updates.md`), written by
  `go run ./tools/release -manifest` of the CLI tag before `SHA256SUMS`, which lists it; attested like the rest.
  The CLI tag must be one whose release tool has `-manifest` (0.4.0 and later).
- Keep `RELEASE-NOTES.md` short: what it is, one line per download, the install link on the site, one line for
  checksums/attestation/NOTICE. Only `@VERSION@`, `@CLI_VERSION@`, `@CLI_TAG@` are replaced.
- Every package carries the CLI's LICENSE and NOTICE (`yakbd-cli-*`, from the CLI release's archives via
  `tools/fetch-cli.cmake` or `cli-release.sh`); a release with an AppImage must attach the AppImage runtime and
  libfuse source archive `linux/package.sh` writes, and one with the Windows packages the WinUI3Style source archive
  of the pinned commit (`winui3style-source-<commit>.tar.gz`, the release job fetches and checks it).
- Linux: one AppImage per architecture, each built natively (`yakbd-gui-x86_64.AppImage` in an Ubuntu 22.04
  container on x64, `yakbd-gui-aarch64.AppImage` in Ubuntu 24.04 on `ubuntu-24.04-arm`), each with the CLI of its
  architecture and the pinned AppImage runtime of that architecture; one runtime-sources archive covers both.
  Qt's deployment brings only the xcb platform plugin; `linux/package.sh` adds Wayland and offscreen, removes
  the network, EGLFS and test parts the editor does not use, and fails when a plugin the editor needs is missing or a
  binary links a Qt library from outside the package.
- Windows: the style is WinUI3Style, its own plugin `qwinui3style.dll` (LGPL-2.1), never linked into the editor:
  `tools/winui3style.cmake` builds it from the commit pinned in `tools/windows-pins.cmake` (a step of each Windows
  job, MSVC), `package.ps1 -WinUI3Style <dll>` puts it into `qt\plugins\styles\`, and the job checks the installed
  editor loaded it from there and runs `style=winui3` (`--grab` prints the style). Without the plugin the editor
  falls back to Qt's `windows11` silently, so the check matters. QWindowKit (Apache-2.0) is linked statically.
- Windows: `package.ps1` moves Qt and the VC runtime into `qt\` (a private side-by-side assembly the exe's manifest
  names: `-DYAKBD_QT_SUBFOLDER=ON`; PowerShell variable names ignore case, so none may shadow `-Arch`). It copies
  the VC runtime DLLs from the developer shell's `VCToolsRedistDir`. Builds are MSVC, x64 and arm64 natively (Qt has
  arm64 for MSVC only).
- `yakbd-gui-setup.exe` must be built with the Go of the CLI tag's `installer/stub-386.version` and from an LF
  checkout, or the `yakbd.exe` it carries differs from the release's (`make-setup.sh` refuses that).
- macOS: the app is "YAKBD Editor" because "YAKBD" and the CLI "yakbd" collide on a case-insensitive file system.
  It is unsigned (ad-hoc signature only). `macos/package.sh` fails when macdeployqt left out the `macos` style
  plugin (`PlugIns/styles/libqmacstyle.dylib`) or the SVG plugins.
