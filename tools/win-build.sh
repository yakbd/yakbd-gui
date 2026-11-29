#!/usr/bin/env bash
# The editor and its widget tests for Windows x64, built on Linux in a container (no Windows, no GitHub runner):
# llvm-mingw cross compiler + Qt's own win64_llvm_mingw binaries, host tools (moc, rcc) from Qt's Linux package
# through QT_HOST_PATH, the WinUI3Style plugin (tools/winui3style.cmake) and QWindowKit (FetchContent, static).
#
#   tools/win-build.sh [out dir]          (default: build-win-x64 in the repository)
#
# Result: <out>/yakbd-gui-win-x64/ = yakbd-gui.exe, the tst_*.exe, the Qt DLLs and plugins they need (what windeployqt
# would copy; it cannot run on Linux), LICENSES/; every import of every EXE and DLL is checked to be in the folder or
# a Windows system DLL. This is a local test build (UCRT, libc++); release packages are built with MSVC by the
# release workflow. <out>/package/Editor/ is the same editor in the package layout (Qt in qt/ as a private
# assembly, the WinUI3Style plugin in qt/plugins/styles/). tools/win-test-bundle.sh turns both into a bundle for a
# Windows test machine.
#
# Env: CACHE (default ~/.cache/yakbd-win-cross) keeps downloads, the toolchain, Qt and build trees between runs.
#      IMAGE (default yakbd-gui-win-cross, built from tools/docker/win-cross.Dockerfile when missing), NAME (container).
set -euo pipefail

QT_VER=6.12.1
QT_PKGVER=6.12.1-0-202611180427            # Qt online-repository package version (both packages below)
QT_REPO=https://download.qt.io/online/qtsdkrepository
QT_WIN_SUB=windows_x86/desktop/qt6_6121/qt6_6121_llvm_mingw
QT_WIN_PKG=qt.qt6.6121.win64_llvm_mingw     # Qt built with llvm-mingw 20260602 (clang 22, UCRT, libc++)
QT_WIN_ARCHIVES="qtbase-Windows qtsvg-Windows llvm-mingw-20260602-ucrt-x86_64-runtime"
QT_LNX_SUB=linux_x64/desktop/qt6_6121/qt6_6121
QT_LNX_PKG=qt.qt6.6121.linux_gcc_64
QT_LNX_ARCHIVES="qtbase-Linux qtsvg-Linux icu-linux"
LLVM_MINGW=20260602                         # the release Qt's package was built with (see its runtime archive)
LLVM_MINGW_TAR=llvm-mingw-${LLVM_MINGW}-ucrt-ubuntu-22.04-x86_64.tar.xz
LLVM_MINGW_SHA256=9d191203f9768ead60662d3ae53cdf28e0a28b1e6d44b7f329b9202cb2add337

SRC=$(cd "$(dirname "$0")/.." && pwd)

# ---- host side: build the image once, run this script inside it ----------------------------------------------
if [ "${1:-}" != "--inside" ]; then
    OUT=${1:-$SRC/build-win-x64}
    CACHE=${CACHE:-$HOME/.cache/yakbd-win-cross}
    IMAGE=${IMAGE:-yakbd-gui-win-cross}
    mkdir -p "$CACHE" "$OUT"
    if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
        docker build -t "$IMAGE" -f "$SRC/tools/docker/win-cross.Dockerfile" "$SRC/tools/docker"
    fi
    exec docker run --rm --name "${NAME:-yakbd-gui-win-cross}" \
        -v "$CACHE:/cache" -v "$SRC:/src:ro" -v "$(cd "$OUT" && pwd):/out" "$IMAGE" bash /src/tools/win-build.sh --inside
fi

# ---- inside the container -------------------------------------------------------------------------------------
C=/cache; O=/out
DL=$C/downloads; mkdir -p "$DL" "$C/build"

# A Qt package from the online repository: archives named by prefix, SHA-1 checked, extracted into $dest once.
qt_package() { # sub pkg dest prefixes...
    local sub=$1 pkg=$2 dest=$3; shift 3
    [ -f "$dest/.complete-$QT_PKGVER" ] && return 0
    local xml; xml="$DL/${sub//\//_}.xml"
    [ -s "$xml" ] || curl -sfL "$QT_REPO/$sub/Updates.xml" -o "$xml"
    local block archives
    block=$(awk -v p="<Name>$pkg</Name>" 'index($0,p){f=1} f{print} f&&/<\/PackageUpdate>/{exit}' "$xml")
    echo "$block" | grep -q "<Version>$QT_PKGVER</Version>" || { echo "Qt package $pkg is not $QT_PKGVER" >&2; exit 1; }
    archives=$(echo "$block" | sed -n 's:.*<DownloadableArchives>\(.*\)</DownloadableArchives>.*:\1:p' | tr -d ' ' | tr , ' ')
    rm -rf "$dest.tmp"; mkdir -p "$dest.tmp/x" "$dest"
    local want a f found
    for want in "$@"; do
        found=""
        for a in $archives; do
            case $a in "$want"*) found=$a ;; esac
        done
        [ -n "$found" ] || { echo "no archive $want in $pkg" >&2; exit 1; }
        f=$DL/$QT_PKGVER$found
        if [ ! -s "$f" ]; then
            curl -sfL "$QT_REPO/$sub/$pkg/$QT_PKGVER$found" -o "$f.part"
            curl -sfL "$QT_REPO/$sub/$pkg/$QT_PKGVER$found.sha1" -o "$f.sha1"
            [ "$(sha1sum "$f.part" | cut -d' ' -f1)" = "$(tr -d ' \n' < "$f.sha1")" ] || { echo "sha1 $found" >&2; exit 1; }
            mv "$f.part" "$f"
        fi
        rm -rf "$dest.tmp/x"; mkdir -p "$dest.tmp/x"
        7z x -y -snld20 -bso0 -bsp0 "-o$dest.tmp/x" "$f"
        # Qt archives hold 6.12.1/<arch>/... (Windows) or the prefix (Linux); icu and runtime archives hold bare files.
        case $found in
            icu-*) mkdir -p "$dest/lib"; cp -a "$dest.tmp/x/." "$dest/lib/" ;;
            *-runtime.*) mkdir -p "$dest/bin"; cp -a "$dest.tmp/x/." "$dest/bin/" ;;
            *) if [ -d "$dest.tmp/x/$QT_VER" ]; then cp -a "$dest.tmp/x/$QT_VER"/*/. "$dest/"; else cp -a "$dest.tmp/x/." "$dest/"; fi ;;
        esac
    done
    rm -rf "$dest.tmp"
    touch "$dest/.complete-$QT_PKGVER"
}

# 1. toolchain and Qt (Windows target, Linux host tools)
LM=$C/toolchains/llvm-mingw-$LLVM_MINGW
if [ ! -x "$LM/bin/x86_64-w64-mingw32-clang++" ]; then
    [ -s "$DL/$LLVM_MINGW_TAR" ] || curl -sfL "https://github.com/mstorsjo/llvm-mingw/releases/download/$LLVM_MINGW/$LLVM_MINGW_TAR" -o "$DL/$LLVM_MINGW_TAR"
    echo "$LLVM_MINGW_SHA256  $DL/$LLVM_MINGW_TAR" | sha256sum -c -
    rm -rf "$LM"; mkdir -p "$LM"; tar -xJf "$DL/$LLVM_MINGW_TAR" -C "$LM" --strip-components=1
fi
QTW=$C/qt/$QT_VER/llvm-mingw_64; QTL=$C/qt/$QT_VER/gcc_64
# shellcheck disable=SC2086
qt_package "$QT_WIN_SUB" "$QT_WIN_PKG" "$QTW" $QT_WIN_ARCHIVES
# shellcheck disable=SC2086
qt_package "$QT_LNX_SUB" "$QT_LNX_PKG" "$QTL" $QT_LNX_ARCHIVES
echo "== toolchain and Qt ready"

TC=$C/build/llvm-mingw-x86_64.cmake
cat > "$TC" <<EOF
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_C_COMPILER $LM/bin/x86_64-w64-mingw32-clang)
set(CMAKE_CXX_COMPILER $LM/bin/x86_64-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER $LM/bin/x86_64-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH $LM/x86_64-w64-mingw32 $QTW)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
ARGS=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$TC" -DQT_HOST_PATH="$QTL" -DCMAKE_PREFIX_PATH="$QTW")

# 2. the WinUI3Style plugin (its own DLL), then the editor and its tests
B=$C/build/yakbd-gui-win
mkdir -p "$C/build/styles"
cmake -DWORK="$C/build" -DDEST="$C/build/styles" -DARGS="$(IFS=';'; echo "${ARGS[*]}")" -P /src/tools/winui3style.cmake \
    >"$C/build/winui3style.log" 2>&1 || { tail -40 "$C/build/winui3style.log"; exit 1; }
echo "== WinUI3Style plugin built"
cmake -S /src -B "$B" "${ARGS[@]}" -DYAKBD_GUI_TESTS=ON -DYAKBD_GUI_SCREENSHOTS=OFF >"$B.log" 2>&1 || { tail -40 "$B.log"; exit 1; }
cmake --build "$B" >>"$B.log" 2>&1 || { grep -E 'error|FAILED' "$B.log" | head -40; exit 1; }
echo "== editor and tests built"

# 3. deploy: one folder with the exes, Qt and plugins; check every import
D=$O/yakbd-gui-win-x64; rm -rf "$D"; mkdir -p "$D"/{platforms,styles,imageformats,iconengines,LICENSES}
cp "$B/yakbd-gui.exe" "$D/"
find "$B" -maxdepth 2 -name 'tst_*.exe' -exec cp {} "$D/" \;
for m in Core Gui Widgets Svg Test; do cp "$QTW/bin/Qt6$m.dll" "$D/"; done
cp "$QTW/plugins/platforms/qwindows.dll" "$QTW/plugins/platforms/qoffscreen.dll" "$D/platforms/"
cp "$QTW/plugins/styles/"*.dll "$D/styles/"
cp "$C/build/styles/qwinui3style.dll" "$D/styles/"
for p in qsvg qico; do cp "$QTW/plugins/imageformats/$p.dll" "$D/imageformats/"; done
cp "$QTW/plugins/iconengines/qsvgicon.dll" "$D/iconengines/"
for r in libc++.dll libunwind.dll libwinpthread-1.dll; do
    [ -f "$QTW/bin/$r" ] && cp "$QTW/bin/$r" "$D/"
done
cp /src/LICENSE /src/NOTICE "$D/LICENSES/"
cp /src/third_party/licenses/*.txt "$D/LICENSES/"
SYS="kernel32 user32 gdi32 gdiplus advapi32 shell32 ole32 oleaut32 dwmapi uxtheme imm32 winmm ws2_32 version comdlg32
 setupapi shlwapi d3d9 d3d11 d3d12 dxgi dwrite d2d1 netapi32 userenv authz mpr crypt32 bcrypt ncrypt ntdll opengl32 dcomp
 shcore wtsapi32 winspool.drv comctl32 secur32 iphlpapi dnsapi wininet uiautomationcore msvcrt rpcrt4 usp10 propsys
 runtimeobject mscms"
missing=""
while IFS= read -r -d '' f; do
    for dll in $("$LM/bin/llvm-readobj" --coff-imports "$f" | sed -n 's/^ *Name: *\(.*\.dll\)$/\1/Ip' | tr 'A-Z' 'a-z' | sort -u); do
        case $dll in api-ms-win-*|ext-ms-*) continue ;; esac
        # shellcheck disable=SC2086
        case " $(echo $SYS) " in *" ${dll%.dll} "*|*" $dll "*) continue ;; esac
        ls "$D" | tr 'A-Z' 'a-z' | grep -qx "$dll" || missing="$missing ${f#"$D"/}->$dll"
    done
done < <(find "$D" \( -name '*.exe' -o -name '*.dll' \) -print0)
[ -z "$missing" ] || { echo "missing imports:$missing" >&2; exit 1; }
{
    echo "qt=$QT_VER ($QT_PKGVER, $QT_WIN_PKG) compiler=llvm-mingw $LLVM_MINGW"
    grep -h '^set(\(QWINDOWKIT\|WINUI3STYLE\)_COMMIT' /src/tools/windows-pins.cmake
    echo "folder=$(du -sk "$D" | cut -f1) KiB, exes: $(cd "$D" && ls ./*.exe | tr '\n' ' ')"
} | tee "$O/build-info.txt"

# 4. the package layout (what packaging/windows/package.ps1 makes of the MSVC build, here with this build's Qt and
#    runtime): <out>/package/Editor/ = yakbd-gui.exe built with YAKBD_QT_SUBFOLDER, qt.conf, LICENSE, NOTICE,
#    licenses/, and qt/ = the DLLs as the private assembly "qt" (qt.manifest) with plugins/ (qwinui3style.dll in
#    plugins/styles/). tools/win-test-bundle.sh adds CLI/yakbd.exe beside it.
B2=$C/build/yakbd-gui-win-package
cmake -S /src -B "$B2" "${ARGS[@]}" -DYAKBD_GUI_TESTS=OFF -DYAKBD_QT_SUBFOLDER=ON >"$B2.log" 2>&1 || { tail -40 "$B2.log"; exit 1; }
cmake --build "$B2" --target yakbd-gui >>"$B2.log" 2>&1 || { grep -E 'error|FAILED' "$B2.log" | head -40; exit 1; }
"$LM/bin/llvm-readobj" --coff-resources "$B2/yakbd-gui.exe" | grep -Eq 'MANIFEST|ID 24\b' \
    || { echo "yakbd-gui.exe has no manifest resource" >&2; exit 1; }
grep -a -q 'name="qt"' "$B2/yakbd-gui.exe" || { echo "the exe's manifest does not name the assembly qt" >&2; exit 1; }
P=$O/package/Editor; rm -rf "$O/package"; mkdir -p "$P/qt/plugins" "$P/licenses"
cp "$B2/yakbd-gui.exe" "$P/"
cp "$D"/*.dll "$P/qt/"
rm -f "$P/qt/Qt6Test.dll"
cp -r "$D"/platforms "$D"/styles "$D"/imageformats "$D"/iconengines "$P/qt/plugins/"
rm -f "$P/qt/plugins/platforms/qoffscreen.dll"
{
    printf '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n'
    printf '<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">\r\n'
    printf '  <assemblyIdentity type="win32" name="qt" version="6.12.1.0" processorArchitecture="amd64"/>\r\n'
    for f in $(cd "$P/qt" && ls ./*.dll | sed 's|^\./||' | sort); do printf '  <file name="%s"/>\r\n' "$f"; done
    printf '</assembly>\r\n'
} > "$P/qt/qt.manifest"
printf '[Paths]\r\nPrefix = qt\r\n' > "$P/qt.conf"
cp /src/LICENSE /src/NOTICE "$P/"
cp /src/third_party/licenses/*.txt "$P/licenses/"
echo "package layout: $(find "$P" -type f | wc -l) files, $(ls "$P/qt"/*.dll | wc -l) DLLs in qt/" | tee -a "$O/build-info.txt"
