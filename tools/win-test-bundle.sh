#!/bin/sh
# A test bundle for a Windows machine (a Hyper-V guest or any Windows 10/11 x64 PC) from tools/win-build.sh's folder:
#
#   tools/win-test-bundle.sh <win-build out dir> <bundle dir>
#
# The bundle: app.zip (yakbd-gui-win-x64/ = the editor, the tst_*.exe, Qt, yakbd.exe; package/ = Editor/ in the
# package layout and CLI/yakbd.exe; data/ = tests/data byte for byte), run.ps1 and uia-smoke.ps1 (tests/windows/).
# Copy the folder to C:\yk and run C:\yk\run.ps1 in an interactive desktop session (Windows PowerShell 5.1, elevated
# not needed); results land in C:\yk\results\, with summary.txt (one line per test function and check: PASS,
# FAIL <reason>, SKIP <reason>, INFO; last line the counts).
#
# yakbd.exe: YAKBD_EXE=<path> to use one; otherwise built here with Go from the yakbd-cli tag pinned in
# tools/cli-pins.cmake, with the release's flags (the release has no separate Windows yakbd.exe; packaging/cli-release.sh
# checks such a build against the released setup, this script does not).
set -eu
src=$(cd "$(dirname "$0")/.." && pwd)
[ $# -eq 2 ] || { echo "usage: $0 <win-build out dir> <bundle dir>" >&2; exit 2; }
app=$(cd "$1" && pwd)/yakbd-gui-win-x64
[ -f "$app/yakbd-gui.exe" ] || { echo "no yakbd-gui.exe in $app (run tools/win-build.sh first)" >&2; exit 1; }
mkdir -p "$2"
out=$(cd "$2" && pwd)
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT

cp -a "$app" "$stage/yakbd-gui-win-x64"
if [ -n "${YAKBD_EXE:-}" ]; then
  cp "$YAKBD_EXE" "$stage/yakbd-gui-win-x64/yakbd.exe"
  echo "yakbd.exe: $YAKBD_EXE"
else
  tag=$(sed -n 's/^set(YAKBD_CLI_TAG "\(.*\)")$/\1/p' "$src/tools/cli-pins.cmake")
  git -c advice.detachedHead=false clone -q --depth 1 --branch "$tag" https://github.com/yakbd/yakbd-cli "$stage/cli"
  (cd "$stage/cli" && env CGO_ENABLED=0 GOFLAGS= GOEXPERIMENT= GOOS=windows GOARCH=amd64 GOAMD64=v1 \
    go build -o "$stage/yakbd-gui-win-x64/yakbd.exe" -trimpath -buildvcs=false \
    -ldflags="-s -w -buildid= -X github.com/yakbd/yakbd-cli/internal/cli.Release=${tag#v}" ./cmd/yakbd)
  echo "yakbd.exe: built from yakbd-cli $tag"
fi
# The package layout (win-build.sh's package/Editor) with the same yakbd.exe in package/CLI, as the setup installs it.
win=$(cd "$1" && pwd)
if [ -f "$win/package/Editor/yakbd-gui.exe" ]; then
  cp -a "$win/package" "$stage/package"
  mkdir -p "$stage/package/CLI"
  cp "$stage/yakbd-gui-win-x64/yakbd.exe" "$stage/package/CLI/"
fi
cp -a "$src/tests/data" "$stage/data"
rm -f "$out/app.zip"
(cd "$stage" && if [ -d package ]; then zip -qr "$out/app.zip" yakbd-gui-win-x64 data package; else zip -qr "$out/app.zip" yakbd-gui-win-x64 data; fi)
cp "$src/tests/windows/run.ps1" "$src/tests/windows/uia-smoke.ps1" "$out/"
echo "bundle: $out ($(du -k "$out/app.zip" | cut -f1) KiB app.zip)"
