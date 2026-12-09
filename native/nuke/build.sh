#!/bin/bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
sdk="${NUKE_SDK:-/Applications/Nuke17.1v2.app/Contents/MacOS}"
if [[ -d "$sdk/Contents/MacOS" ]]; then sdk="$sdk/Contents/MacOS"; fi
if [[ ! -f "$sdk/include/DDImage/PlanarIop.h" || ! -f "$sdk/libDDImage.dylib" ]]; then
    printf 'Set NUKE_SDK to the macOS Nuke 17.1 app or its Contents/MacOS directory.\n' >&2
    exit 1
fi
out="$root/dist/nuke"
work="$root/.local/nuke-build"
mkdir -p "$work" "$out"
export TMPDIR="$work/"
stage="$(mktemp -d "$work/build.XXXXXXXX")"
trap 'rm -rf "$stage"' EXIT

"${CXX:-/usr/bin/clang++}" -std=c++17 -arch arm64 -mmacosx-version-min=12.0 -O2 -bundle \
    -isystem "$sdk/include" -isystem "$sdk/include/ndk" -isystem "$sdk/include/fdk" -isystem "$sdk/include/usg" \
    -I"$root/native/common" "$root/native/nuke/CorridorKey2.cpp" "$root/native/common/Keyer.cpp" \
    -L"$sdk" -lDDImage -lcurl -Wl,-rpath,@executable_path -o "$stage/CorridorKey2.dylib"
python3 -B "$root/tools/prepare_nuke.py" "${CK2_NUKE_REF_ROOT:-$root/.local/CorridorKey2.0-Nuke}" "$stage"
cp "$root/native/nuke/"{menu,ck2_shot,ck2_shot_job}.py "$stage/"
mv -f "$stage/"{CorridorKey2.dylib,menu.py,ck2_shot.py,ck2_shot_job.py,ck2_shot_graph.py,CorridorKey-Nuke-LICENSE.txt} "$out/"
printf 'Add to NUKE_PATH: %s\n' "$out"
