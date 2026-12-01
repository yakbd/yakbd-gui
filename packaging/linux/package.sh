#!/bin/sh
# Linux package: an AppImage for the build machine's architecture, with the yakbd CLI next to the editor:
# yakbd-gui-x86_64.AppImage or yakbd-gui-aarch64.AppImage (version-free, so releases/latest/download links work).
# Build it natively: x86-64 on x86-64, ARM64 on ARM64; the yakbd binary must be the same architecture.
#   packaging/linux/package.sh <build dir> <yakbd binary> <output dir> [<folder with yakbd-cli-LICENSE and -NOTICE>]
# The last folder defaults to the binary's (tools/fetch-cli.cmake puts them there). The output also gets
# appimage-runtime-sources-<version>.tar.gz: the source of the AppImage runtime and of the libfuse (LGPL-2.1) built
# into it, which every release with the AppImage carries (NOTICE).
# Needs curl, tar and (for the AppImage) FUSE or APPIMAGE_EXTRACT_AND_RUN=1. The AppImage tools are pinned by
# version and SHA-256 below.
set -eu
build=$(cd "$1" && pwd)
cli=$2
out=$3
clidocs=${4:-$(dirname "$cli")}
for doc in LICENSE NOTICE; do
  [ -f "$clidocs/yakbd-cli-$doc" ] || { echo "missing $clidocs/yakbd-cli-$doc (the CLI's $doc must ship with it)"; exit 1; }
done
mkdir -p "$out"
out=$(cd "$out" && pwd)
ver=$(sed -n "s/^YAKBD_GUI_VERSION_FULL:STRING=//p" "$build/CMakeCache.txt")
arch=$(uname -m)
case $arch in
  x86_64)
    appimagetool_sha256=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
    runtime_sha256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d ;;
  aarch64)
    appimagetool_sha256=f0837e7448a0c1e4e650a93bb3e85802546e60654ef287576f46c71c126a9158
    runtime_sha256=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444 ;;
  *) echo "no AppImage for $arch (x86_64 and aarch64 only)"; exit 1 ;;
esac
appimage="yakbd-gui-$arch.AppImage"
name="yakbd-gui-$ver-linux-$arch"
tmpdir="$out/.work"
rm -rf "$tmpdir"
mkdir -p "$tmpdir"

# 1. Install with Qt's deployment script (Qt libraries and plugins next to the binary).
stage="$tmpdir/$name"
cmake --install "$build" --prefix "$stage" >/dev/null
# The deployment script brings only the xcb platform plugin: add Wayland, and offscreen for headless checks.
qtprefix=$(cd "$(sed -n "s/^Qt6_DIR:PATH=//p" "$build/CMakeCache.txt")/../../.." && pwd)
for p in libqwayland.so libqoffscreen.so; do
  cp "$qtprefix/plugins/platforms/$p" "$stage/plugins/platforms/"
done
# The editor is a Qt Widgets app (Fusion is built into Qt Widgets) with no network code that loads only SVG and ICO
# images: the test library, the network plugins and library, the EGLFS and evdev input plugins and the other image
# formats are left out.
rm -rf "$stage/plugins/egldeviceintegrations" "$stage/plugins/tls" "$stage/plugins/networkinformation" \
  "$stage/plugins/generic"
rm -f "$stage/plugins/imageformats/libqjpeg.so" "$stage/plugins/imageformats/libqgif.so"
rm -f "$stage"/lib/libQt6EglFS*.so* "$stage"/lib/libQt6EglFs*.so* "$stage"/lib/libQt6Network.so* "$stage"/lib/libQt6Test.so*
# What the editor needs on every desktop: X11 and Wayland (with client-side decorations), the GTK and portal
# platform themes (colours, dark mode, file dialogs), SVG icons.
for p in platforms/libqxcb.so platforms/libqwayland.so platforms/libqoffscreen.so \
  platformthemes/libqgtk3.so platformthemes/libqxdgdesktopportal.so \
  wayland-shell-integration/libxdg-shell.so wayland-decoration-client/libbradient.so \
  iconengines/libqsvgicon.so imageformats/libqsvg.so imageformats/libqico.so; do
  [ -f "$stage/plugins/$p" ] || { echo "the package lacks plugins/$p"; exit 1; }
done
# Every Qt library a binary or plugin links is in the package (found through its RUNPATH, never the build's Qt).
missing=$(find "$stage/bin/yakbd-gui" "$stage/lib" "$stage/plugins" -type f \( -name 'yakbd-gui' -o -name '*.so*' \) \
  -exec sh -c 'LD_LIBRARY_PATH= ldd "$1" | sed -n "s|^[[:space:]]*\(libQt6[^ ]*\) => \(.*\)|$1: \1 => \2|p"' _ {} \; |
  grep -v "=> $stage/" || true)
[ -z "$missing" ] || { echo "Qt libraries from outside the package:"; echo "$missing"; exit 1; }
# The oldest glibc the package runs on: the newest GLIBC_ symbol version any of its binaries names.
glibc=$(find "$stage/bin/yakbd-gui" "$stage/lib" "$stage/plugins" -type f \( -name 'yakbd-gui' -o -name '*.so*' \) \
  -exec grep -aoh 'GLIBC_2\.[0-9]*' {} + | sort -uV | tail -1)
echo "$arch package needs glibc ${glibc#GLIBC_} or later"
install -m 0755 "$cli" "$stage/bin/yakbd"
install -m 0644 "$clidocs/yakbd-cli-LICENSE" "$clidocs/yakbd-cli-NOTICE" "$stage/bin/"
"$stage/bin/yakbd" version

# 2. AppImage
tools="$tmpdir/tools"
mkdir -p "$tools"
fetch() { # url sha256 file
  curl -fsSL --retry 5 --retry-all-errors --retry-delay 10 -o "$3" "$1" # GitHub release downloads fail now and then (HTTP 618)
  echo "$2  $3" | sha256sum -c -
}
fetch "https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-$arch.AppImage" \
  "$appimagetool_sha256" "$tools/appimagetool"
fetch "https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-$arch" \
  "$runtime_sha256" "$tools/runtime"
chmod +x "$tools/appimagetool"
# Source of what the AppImage embeds: the runtime at its tag (build scripts, libfuse patch) and libfuse 3.15.0.
srcdir="$tmpdir/appimage-runtime-sources-$ver"
mkdir -p "$srcdir"
fetch https://github.com/libfuse/libfuse/releases/download/fuse-3.15.0/fuse-3.15.0.tar.xz \
  70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0 "$srcdir/fuse-3.15.0.tar.xz"
curl -fsSL -o "$srcdir/type2-runtime-20251108-source.tar.gz" \
  https://github.com/AppImage/type2-runtime/archive/refs/tags/20251108.tar.gz
cat > "$srcdir/README.txt" <<EOF
Source of the AppImage type 2 runtime that the YAKBD Editor AppImages (yakbd-gui-x86_64.AppImage and
yakbd-gui-aarch64.AppImage, version $ver) begin with; the same sources build the runtime for each architecture:
- type2-runtime-20251108-source.tar.gz: https://github.com/AppImage/type2-runtime at tag 20251108 (MIT): the runtime,
  its build scripts (scripts/) and the patch it applies to libfuse (patches/libfuse/mount.c.diff).
- fuse-3.15.0.tar.xz: libfuse 3.15.0 (LGPL-2.1), the release the runtime is built from, unchanged
  (SHA-256 70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0).
The other libraries built into the runtime are listed in the editor's NOTICE.
EOF
tar -C "$tmpdir" -czf "$out/appimage-runtime-sources-$ver.tar.gz" "appimage-runtime-sources-$ver"
appdir="$tmpdir/AppDir"
mkdir -p "$appdir/usr"
cp -a "$stage/." "$appdir/usr/"
cp "$stage/share/applications/io.github.yakbd.gui.desktop" "$appdir/"
cp "$stage/share/icons/hicolor/scalable/apps/io.github.yakbd.gui.svg" "$appdir/"
cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
exec "$here/usr/bin/yakbd-gui" "$@"
EOF
chmod +x "$appdir/AppRun"
ARCH=$arch "$tools/appimagetool" --appimage-extract-and-run --runtime-file "$tools/runtime" --no-appstream \
  --mksquashfs-opt -b --mksquashfs-opt 1M --mksquashfs-opt -Xcompression-level --mksquashfs-opt 19 \
  "$appdir" "$out/$appimage"

rm -rf "$tmpdir"
(cd "$out" && sha256sum "$appimage" "appimage-runtime-sources-$ver.tar.gz" > "$name.SHA256SUMS")
ls -l "$out"
