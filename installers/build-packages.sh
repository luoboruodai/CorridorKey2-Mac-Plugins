#!/bin/bash
# Assemble the double-click macOS installer zips from previously built dist/ payloads.
# Requires: dist/ae and dist/nuke builds, the pinned CVT checkout, and a uv arm64 binary.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-"$root/dist/installers"}
uv_bin=${UV_BIN:-$(command -v uv || true)}
cvt=${CK2_CVT_ROOT:-"$root/.local/cvt-corridorkey2"}

[[ $(uname -s) == Darwin ]] || { printf 'Build the packages on macOS (ditto is required).\n' >&2; exit 1; }
[[ -n $uv_bin && -x $uv_bin ]] || { printf 'uv not found; install uv or set UV_BIN.\n' >&2; exit 1; }
[[ -x "$root/dist/ae/CorridorKey 2.plugin/Contents/MacOS/CorridorKey2" ]] || { printf 'Build the AE plug-in first (native/ae/build.sh).\n' >&2; exit 1; }
[[ -f "$root/dist/nuke/CorridorKey2.dylib" ]] || { printf 'Build the Nuke plug-in first (native/nuke/build.sh).\n' >&2; exit 1; }
[[ -f "$cvt/setup/ck2_setup.sh" && -f "$cvt/setup/weights.sha256" ]] || { printf 'Pinned CVT checkout missing; see README or set CK2_CVT_ROOT.\n' >&2; exit 1; }
(cd "$cvt/worker" && printf '%s  %s\n' \
    'bb8416217aaf869813242b2b26932354a4f56fb88635079558f4dcdb28e004c2' ck2_mps.py \
    '8df7c211fc77db3a065d9f9661fd99081f7eb98c62a938536df8944eb553cd9f' ck2_worker.py \
    | shasum -a 256 -c --quiet -) || { printf 'CVT worker files do not match the pinned SHA-256.\n' >&2; exit 1; }

mkdir -p "$out"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT

assemble() {
    local kind=$1 dir=$2 script=$3
    local pkg="$stage/$dir"
    mkdir -p "$pkg/lib" "$pkg/payload/runtime/worker" "$pkg/payload/runtime/reference/worker" \
             "$pkg/payload/runtime/bin" "$pkg/payload/runtime/tools"
    cp "$root/installers/mac/lib/common.sh" "$pkg/lib/common.sh"
    cp "$root/installers/mac/$script" "$pkg/$script"
    cp "$root/installers/mac/README.txt" "$pkg/README.txt"
    cp "$root/worker/corridorkey_worker.py" "$pkg/payload/runtime/worker/"
    cp -R "$cvt/setup" "$pkg/payload/runtime/reference/setup"
    cp "$cvt/worker/ck2_mps.py" "$cvt/worker/ck2_worker.py" "$cvt/worker/ck2_progress.py" \
       "$pkg/payload/runtime/reference/worker/"
    cp "$root/tools/start-worker.command" "$pkg/payload/runtime/start-worker.command"
    cp "$root/tools/setup-model.command" "$pkg/payload/runtime/tools/setup-model.command"
    cp "$root/installers/mac/Install CorridorKey Model.command" "$pkg/payload/runtime/Install CorridorKey Model.command"
    cp "$uv_bin" "$pkg/payload/runtime/bin/uv"
    cp "$root/LICENSE" "$root/licenses/Creative-Video-Tips.txt" "$root/installers/licenses/uv-MIT.txt" \
       "$pkg/payload/runtime/"
    if [[ $kind == ae ]]; then
        mkdir -p "$pkg/payload/ae"
        cp -R "$root/dist/ae/CorridorKey 2.plugin" "$pkg/payload/ae/"
    else
        mkdir -p "$pkg/payload/nuke"
        local f
        for f in CorridorKey2.dylib menu.py ck2_shot.py ck2_shot_job.py ck2_shot_graph.py CorridorKey-Nuke-LICENSE.txt; do
            cp "$root/dist/nuke/$f" "$pkg/payload/nuke/"
        done
    fi
    find "$pkg" -name '.DS_Store' -delete
    find "$pkg" -name '__pycache__' -type d -prune -exec rm -rf {} +
    chmod +x "$pkg/$script" "$pkg/payload/runtime/start-worker.command" \
             "$pkg/payload/runtime/Install CorridorKey Model.command" "$pkg/payload/runtime/bin/uv"
    (cd "$stage" && ditto -c -k --sequesterRsrc --keepParent "$dir" "$out/$dir.zip")
    printf 'Built %s\n' "$out/$dir.zip"
}

assemble ae CorridorKey2-AE-macOS-arm64 'Install CorridorKey 2 AE.command'
assemble nuke CorridorKey2-Nuke17.1-macOS-arm64 'Install CorridorKey 2 Nuke.command'
(cd "$out" && shasum -a 256 CorridorKey2-AE-macOS-arm64.zip CorridorKey2-Nuke17.1-macOS-arm64.zip > SHA256SUMS.txt)
ls -lh "$out"
