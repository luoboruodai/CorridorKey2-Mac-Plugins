#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
if [[ -f "$here/worker/corridorkey_worker.py" ]]; then root="$here"; else root=$(cd "$here/.." && pwd); fi
model=${CK2_MODEL_DIR:-"$HOME/CorridorKey"}
py=${CK2_MODEL_PYTHON:-"$model/.venv/bin/python"}
if [[ -z ${CK2_MODEL_PYTHON:-} && ! -x "$py" && -f "$model/corridorkey/runtime.py" ]]; then py="$(dirname "$model")/.venv/bin/python"; fi
if [[ ! -x "$py" ]]; then printf 'CVT model Python not found. Run tools/setup-model.command or set CK2_MODEL_PYTHON.\n' >&2; exit 1; fi
if [[ -z ${CK2_CVT_ROOT:-} ]]; then
    if [[ -d "$root/.local/cvt-corridorkey2/worker" ]]; then CK2_CVT_ROOT="$root/.local/cvt-corridorkey2"
    else CK2_CVT_ROOT="$root/reference"; fi
    export CK2_CVT_ROOT
fi
exec "$py" "$root/worker/corridorkey_worker.py" --upstream "$model" --cvt-root "$CK2_CVT_ROOT" "$@"
