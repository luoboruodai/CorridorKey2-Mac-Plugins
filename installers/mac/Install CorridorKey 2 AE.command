#!/bin/bash
set -euo pipefail
source "$(cd "$(dirname "$0")" && pwd)/lib/common.sh"

ck2_say "CorridorKey 2 - After Effects installer (Apple Silicon Mac)"
ck2_check_host
ck2_install_runtime

AE_DIR="$HOME/Library/Application Support/Adobe/Common/Plug-ins/7.0/MediaCore"
[[ -d "$CK2_PAYLOAD/ae/CorridorKey 2.plugin" ]] || ck2_die "the AE plug-in payload is missing."
mkdir -p "$AE_DIR"
cp -R "$CK2_PAYLOAD/ae/CorridorKey 2.plugin" "$AE_DIR/" || ck2_die "could not copy the AE plug-in."
ck2_say "  AE effect -> $AE_DIR/CorridorKey 2.plugin"

ck2_setup_model

ck2_say ""
if pgrep -f "After Effects" >/dev/null 2>&1; then
    ck2_say "After Effects is running: save your work, then restart it to load CorridorKey 2."
else
    ck2_say "Start After Effects, then apply Keying -> CorridorKey 2 to your footage layer."
fi
ck2_say "Set Working RGB to match the project: Scene-linear sRGB / Rec.709 or sRGB (encoded)."
ck2_worker_hint
ck2_say ""
ck2_say "Install finished."
