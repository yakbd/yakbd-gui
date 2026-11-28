#!/bin/sh
# Stand-ins for the YAKBD keyboard runtimes, so that the targets check builds the on-screen targets end to end:
#   tools/runtime-stubs.sh <yakbd-cli checkout> <out>
# writes <out>/androidime-runtime.apk (tools/runtime-stub, run inside the checkout for its apk package) and
# <out>/ios-runtime/ (the checkout's tools/ios-check/stub-runtime). Needs Go. Prints the two paths.
set -eu
cli=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
tmp="$cli/cmd/yakbd-gui-runtime-stub"
mkdir -p "$tmp"
cp "$here/runtime-stub/main.go" "$tmp/main.go"
(cd "$cli" && go run ./cmd/yakbd-gui-runtime-stub "$out") || { rm -r "$tmp"; exit 1; }
rm -r "$tmp"
rm -rf "$out/ios-runtime"
cp -R "$cli/tools/ios-check/stub-runtime" "$out/ios-runtime"
echo "TARGETS_RUNTIME_androidime=$out/androidime-runtime.apk"
echo "TARGETS_RUNTIME_ios=$out/ios-runtime"
