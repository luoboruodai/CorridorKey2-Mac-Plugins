#!/bin/bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
cvt=${CK2_CVT_ROOT:-"$root/.local/cvt-corridorkey2"}
base=${1:-"$HOME/CorridorKey"}
if [[ $# -gt 1 || "$base" != /* || "$base" == / || "$base" == "$HOME" ]]; then
    printf 'Usage: bash tools/setup-model.command [absolute dedicated model folder]\n' >&2; exit 2
fi
if [[ $(uname -m) != arm64 || $(uname -s) != Darwin ]]; then printf 'Apple Silicon macOS required.\n' >&2; exit 1; fi
if [[ ! -f "$cvt/setup/ck2_setup.sh" || ! -f "$cvt/setup/weights.sha256" ]]; then printf 'Set CK2_CVT_ROOT to the pinned CVT source checkout (see README).\n' >&2; exit 1; fi
uv=$(command -v uv) || { printf 'Install uv, then run this setup again.\n' >&2; exit 1; }
code_matches() {
    [[ -d "$base/CorridorKey2.0" ]] && (cd "$base/CorridorKey2.0" && shasum -a 256 -c --quiet "$cvt/setup/corridorkey_files.sha256") >/dev/null 2>&1
}
if [[ -e "$base/CorridorKey2.0" ]] && ! code_matches; then
    printf 'Existing source differs; leaving it untouched. Choose a fresh model folder.\n' >&2; exit 1
fi
if [[ -d "$base" && ! -f "$base/ck2_setup.json" && -n "$(ls -A "$base")" ]] && ! code_matches; then
    printf 'Existing nonempty folder is not a CVT installation. Choose a fresh dedicated folder.\n' >&2; exit 1
fi
stage=$(mktemp -d); trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/setup/bin"
cp "$cvt/setup/ck2_setup.sh" "$stage/setup/"
for file in requirements-lock.txt corridorkey_files.sha256 weights.sha256 wheels; do ln -s "$cvt/setup/$file" "$stage/setup/$file"; done
ln -s "$uv" "$stage/setup/bin/uv"
ln -s "$cvt/worker" "$stage/worker"
# Keep CVT's interactive licence prompt and its model/weight verification.
bash "$stage/setup/ck2_setup.sh" --folder "$base"
