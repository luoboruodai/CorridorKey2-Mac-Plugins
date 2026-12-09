#!/bin/bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
model=${CK2_MODEL_DIR:-"$HOME/CorridorKey"}
py=${CK2_MODEL_PYTHON:-"$model/.venv/bin/python"}
if [[ -z ${CK2_MODEL_PYTHON:-} && ! -x "$py" && -f "$model/corridorkey/runtime.py" ]]; then py="$(dirname "$model")/.venv/bin/python"; fi
if [[ ! -x "$py" ]]; then printf 'CVT model Python not found. Run tools/setup-model.command or set CK2_MODEL_PYTHON.\n' >&2; exit 1; fi
exec "$py" "$root/worker/corridorkey_worker.py" --upstream "$model" --cvt-root "${CK2_CVT_ROOT:-$root/.local/cvt-corridorkey2}" "$@"
