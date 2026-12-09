#!/bin/bash
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$src/../.." && pwd)
sdk=${AE_SDK_ROOT:-"$root/.local/ae-sdk"}
headers=${AE_SDK_HEADERS:-"$sdk/Headers"}
if [[ ! -f "$headers/AE_Effect.h" && -z ${AE_SDK_HEADERS:-} ]]; then headers="$sdk/Examples/Headers"; fi
if [[ ! -f "$headers/AE_Effect.h" || ! -f "$headers/AE_EffectVers.h" ]]; then
    printf 'Set AE_SDK_HEADERS to the After Effects SDK Headers directory, or AE_SDK_ROOT to its SDK/Examples root.\n' >&2
    exit 1
fi
out="$root/dist/ae/CorridorKey 2.plugin"
mkdir -p "$root/.local/ae-build" "$root/dist/ae"
stage=$(mktemp -d "$root/.local/ae-build/build.XXXXXX")
bundle="$stage/CorridorKey 2.plugin"
trap 'if [[ ! -e "$stage/previous.plugin" ]]; then rm -rf "$stage"; fi' EXIT
export TMPDIR="$stage"
mkdir -p "$bundle/Contents/MacOS" "$bundle/Contents/Resources"
xcrun clang++ -std=c++17 -O2 -arch arm64 -mmacosx-version-min=11.0 -bundle \
    -fvisibility=hidden -Wno-pragma-pack -DAE_OS_MAC=1 -isystem "$headers" -isystem "$headers/SP" \
    "$src/CorridorKey2.cpp" "$src/../common/Keyer.cpp" -lcurl \
    -Wl,-exported_symbol,_EffectMain -Wl,-exported_symbol,_PluginDataEntryFunction2 \
    -o "$bundle/Contents/MacOS/CorridorKey2"
# CFBundleOpenBundleResourceMap locates the data fork by CFBundleExecutable.
xcrun clang -E -P -x c -I"$src" -I"$headers" "$src/CorridorKey2.r" -o "$stage/EffectPiPL.r"
xcrun Rez -useDF "$stage/EffectPiPL.r" -o "$bundle/Contents/Resources/CorridorKey2.rsrc"
cp "$src/Info.plist" "$bundle/Contents/Info.plist"
printf 'eFKTFXTC' > "$bundle/Contents/PkgInfo"
plutil -lint "$bundle/Contents/Info.plist"
codesign --force --sign - "$bundle"
codesign --verify --strict "$bundle"
if [[ -e "$out" ]]; then mv "$out" "$stage/previous.plugin"; fi
if ! mv "$bundle" "$out"; then
    if [[ -e "$stage/previous.plugin" ]]; then mv "$stage/previous.plugin" "$out"; fi
    exit 1
fi
rm -rf "$stage/previous.plugin"
printf 'Built %s\n' "$out"
