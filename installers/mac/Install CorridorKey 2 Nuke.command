#!/bin/bash
set -euo pipefail
source "$(cd "$(dirname "$0")" && pwd)/lib/common.sh"

ck2_say "CorridorKey 2 - Nuke 17.1 installer (Apple Silicon Mac)"
ck2_check_host
ck2_install_runtime

NUKE_HOME="$HOME/.nuke"
NUKE_DIR="$NUKE_HOME/CorridorKey2-Mac-Plugins"
[[ -f "$CK2_PAYLOAD/nuke/CorridorKey2.dylib" ]] || ck2_die "the Nuke plug-in payload is missing."
mkdir -p "$NUKE_DIR"
cp -R "$CK2_PAYLOAD/nuke/" "$NUKE_DIR/" || ck2_die "could not copy the Nuke plug-in files."
ck2_say "  Nuke nodes -> $NUKE_DIR"

INIT="$NUKE_HOME/init.py"
CK2_BEGIN='# >>> CorridorKey2-Mac-Plugins (installer) >>>'
CK2_END='# <<< CorridorKey2-Mac-Plugins (installer) <<<'
if [[ -f "$INIT" ]] && grep -qF 'CorridorKey2-Mac-Plugins' "$INIT" && ! grep -qF "$CK2_BEGIN" "$INIT"; then
    ck2_say "  $INIT already configures CorridorKey 2; left unchanged."
else
    if [[ -f "$INIT" ]]; then
        cp "$INIT" "$INIT.ck2-backup-$(date +%Y%m%d-%H%M%S)" || ck2_die "could not back up $INIT."
    fi
    ck2_tmp=$(mktemp)
    if [[ -f "$INIT" ]]; then
        awk -v b="$CK2_BEGIN" -v e="$CK2_END" '$0==b{skip=1;next} $0==e{skip=0;next} !skip' "$INIT" > "$ck2_tmp"
    fi
    {
        cat "$ck2_tmp"
        printf '\n%s\n' "$CK2_BEGIN"
        cat <<'CK2_PY'
import os as _ck2_os
import nuke as _ck2_nuke
_ck2_runtime = _ck2_os.path.expanduser("~/Library/Application Support/CorridorKey2-Mac-Plugins")
_ck2_os.environ.setdefault("CK2_CVT_ROOT", _ck2_runtime + "/reference")
_ck2_nuke.pluginAddPath(_ck2_os.path.join(_ck2_os.path.dirname(_ck2_os.path.abspath(__file__)), "CorridorKey2-Mac-Plugins"))
CK2_PY
        printf '%s\n' "$CK2_END"
    } > "$INIT" || ck2_die "could not update $INIT."
    rm -f "$ck2_tmp"
    ck2_say "  Registered in $INIT (any previous file was backed up next to it)."
fi

ck2_setup_model

ck2_say ""
ck2_say "Restart Nuke 17.1 (a matching Nuke 17.1 licence is required), then use:"
ck2_say "  Keyer -> CorridorKey2 (Native Frame) for the current frame"
ck2_say "  Keyer -> CorridorKey2 (Temporal Shot - Mac) for a whole shot"
ck2_worker_hint
ck2_say ""
ck2_say "Install finished."
