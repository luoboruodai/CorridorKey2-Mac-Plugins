#!/bin/bash
# Double-click model installer/resume launcher for the installed runtime layout.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
export CK2_CVT_ROOT="$root/reference"
export PATH="$root/bin:$PATH"
exec bash "$root/tools/setup-model.command" "$@"
