# Building the editor from source

The editor is C++17 on Qt 6 (Qt Widgets). Qt 6.12.1 is pinned: `tools/getqt.cmake` downloads Qt's official open-source
archives (LGPL) from download.qt.io and checks each against the SHA-1 committed in `tools/qt-pins.cmake` (no Qt
account, no installer, no Python). `tools/update-qt-pins.cmake` regenerates the pins for a Qt update. CMake 3.25 or
later and a C++17 compiler are needed.

The tests run the released `yakbd` tool: on Linux (x86-64 and ARM64) the configure step fetches the release pinned in
`tools/cli-pins.cmake` (checked against its `SHA256SUMS`). Elsewhere, pass `-DYAKBD_CLI=/path/to/yakbd`. While the
editor needs a CLI that is not released yet, `YAKBD_CLI_COMMIT` in that file names a yakbd-cli commit: the Linux
workflow builds `yakbd` from it into `build/cli/`, and a local build passes `-DYAKBD_CLI=` with a `yakbd` built from it.

## Linux

x86-64 and ARM64, natively (no cross build). The x86-64 release build host is Ubuntu 22.04, so its binaries run on
glibc 2.35 and later, and `tools/docker/build.Dockerfile` is that environment, the same as CI. ARM64 builds on Ubuntu
24.04 (CI: the `ubuntu-24.04-arm` runner), because Qt's ARM64 build itself needs glibc 2.38. That AppImage runs on
glibc 2.38 and later (Ubuntu 24.04, Debian 13, Fedora 39 and newer; not Debian 12 or Raspberry Pi OS 12).
`tools/linux-build-deps.sh` lists the packages (a C++ compiler, Ninja, OpenGL/EGL and xkbcommon headers, the X11
and GTK runtime libraries, Xvfb for the screenshot test) and installs a pinned CMake, and `packaging/linux/package.sh`
prints the glibc the package needs.

    cmake -DPLATFORM=linux_gcc_64 -DDEST=$HOME/qt-6.12.1 -P tools/getqt.cmake      # ARM64: linux_gcc_arm64
    cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$HOME/qt-6.12.1
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./build/yakbd-gui
    sh packaging/linux/package.sh build build/cli/yakbd dist     # AppImage of this machine's architecture + runtime sources

## Windows

x64 or ARM64, natively, with Visual Studio 2022 or later and the C++ tools of that architecture. The build fetches
QWindowKit (Apache-2.0, the title bar and Mica; linked statically) at the commit pinned in `tools/windows-pins.cmake`.
The WinUI3Style style (LGPL-2.1) is built separately, as its own plugin `qwinui3style.dll`, never linked into the
editor. Without it, the editor falls back to Qt's `windows11` style.

    cmake -DPLATFORM=win64_msvc2022_64 -DDEST=C:/qt -P tools/getqt.cmake      # ARM64: win64_msvc2022_arm64
    # in a "Developer PowerShell for VS" of the same architecture:
    cmake "-DWORK=C:/winui3style" "-DDEST=C:/winui3style/out" "-DARGS=-G;Ninja;-DCMAKE_PREFIX_PATH=C:/qt" -P tools/winui3style.cmake
    cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=C:/qt -DYAKBD_CLI=C:/path/to/yakbd.exe -DYAKBD_QT_SUBFOLDER=ON
    cmake --build build
    pwsh packaging/windows/package.ps1 -Build build -Arch x64 -Out dist -WinUI3Style C:/winui3style/out/qwinui3style.dll

That gives `dist\payload-x64\`, the installed `YAKBD\Editor\` folder: `yakbd-gui.exe`, `qt.conf` and the licence
texts, with Qt, its plugins (the style in `qt\plugins\styles\`) and the Visual C++ runtime in `qt\`, a private
side-by-side assembly the exe's manifest names (so Windows finds it without PATH; `YAKBD_QT_SUBFOLDER=ON` adds that
manifest, and such an exe starts only with `qt\` beside it). The editor finds the CLI at `..\CLI\yakbd.exe`, beside
itself, or on PATH.

Without Windows: `tools/win-build.sh` cross-builds the editor and its tests for x64 on Linux in a container
(llvm-mingw and Qt's llvm-mingw build, the same WinUI3Style plugin and QWindowKit), as one folder and in the package
layout, and `tools/win-test-bundle.sh` turns that into a bundle whose `run.ps1` runs the tests and the editor checks on a
Windows 10/11 PC or VM. Releases are built with MSVC.

`packaging/cli-release.sh <tag> cli` (Linux or macOS, with gh and Go) fetches and checks a yakbd-cli release and
rebuilds its Windows `yakbd.exe` from the tag, and `packaging/windows/make-setup.sh` then turns the x64 and ARM64
payloads into `yakbd-gui-setup.exe` with the tag's own `tools/toolsetup` (`-editor`, `-editor-json`). Use the Go
version named in the tag's `installer/stub-386.version`: only then is every `yakbd.exe` byte-identical to the one
the release's `yakbd-cli-setup.exe` carries, which both scripts check.

## macOS

With the Xcode command-line tools:

    cmake -DPLATFORM=clang_64 -DDEST=$HOME/qt-6.12.1 -P tools/getqt.cmake
    cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/qt-6.12.1 -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DYAKBD_CLI=/path/to/yakbd
    cmake --build build --parallel
    sh packaging/macos/package.sh build cli/macos/yakbd dist cli     # the release's universal yakbd (cli-release.sh)

Run `open "build/YAKBD Editor.app"`. The packaged app holds the CLI next to the editor's executable.

## Options for testing

`-style NAME` (or `QT_STYLE_OVERRIDE`) overrides the widget style (`winui3` on Windows, `macos` on macOS, the platform
theme's on Linux; Fusion under Windows high contrast). The editor takes these options:

| option | what it does |
|---|---|
| `--self-test FILE` | open, edit, save, reopen and validate without a window |
| `--grab out.png` | take a screenshot and quit |
| `--appearance light\|dark` | force the appearance |
| `--page NAME`, `--select POINTER` | open a page, select a key or field |
| `--show-all-keys` | the Keyboard page shows all keys for this run (its Show all keys box) |
| `--validate` | validate at start |
| `--target NAME`, `--build DIR` | pick a target; build everything for it into a folder ([targets](targets.md)) |

Platform checks: `tools/distro-check.sh` (the AppImage on several distributions in containers),
`tools/desktop-check.sh` (KDE Plasma and Wayland), `tools/macos-desktop-check.sh` (the packaged app on a Mac) and
`tools/targets-check.sh <editor> <out> [layouts]` (runs `--build` and `--self-test` for each layout and target,
compares every result with what `yakbd` says about the layout, and writes `<out>/summary.txt`, one PASS/FAIL line
per case; the **Targets check** workflow, `.github/workflows/targets-check.yml`, runs it on Linux and macOS with a
`yakbd` built from a given yakbd-cli branch; `TARGETS_CLI=<yakbd> tools/desktop-check.sh dist` runs it on KDE
Plasma, and `tools/macos-desktop-check.sh` with `YAKBD_CLI` set checks the Layout › Target menu). What ran where is
in [VERIFIED.md](../VERIFIED.md).
